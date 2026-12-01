#include "TestFramework.h"
#include "CookedPayload.h"
#include "IAssetByteSource.h"
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <vector>

namespace {
using namespace JetEngine;
struct Fixture {
    std::vector<std::uint8_t> bytes;
    Asset::CookedPayloadDesc expected;
};
std::string Root() {
    const char* value = std::getenv("JETENGINE_COOKED_FIXTURES");
    return value ? value : "DerivedData/CookedFixtures";
}
Fixture Load(const char* requested) {
    std::ifstream index(Root() + "/index.txt");
    JET_CHECK(index.good());
    std::string path, id, key, digest;
    unsigned kind = 0;
    std::uint64_t size = 0;
    while (index >> path >> kind >> id >> key >> digest >> size) {
        if (path != requested) {
            continue;
        }
        Fixture fixture;
        JET_CHECK(Asset::TryParseAssetId(id, fixture.expected.id));
        JET_CHECK(Asset::TryParseContentKey(key, fixture.expected.key));
        JET_CHECK(Asset::TryParseContentKey(digest, fixture.expected.digest));
        fixture.expected.kind = static_cast<Asset::AssetKind>(kind);
        fixture.expected.byteSize = size;
        std::ifstream file(Root() + "/" + path, std::ios::binary);
        JET_CHECK(file.good());
        fixture.bytes.assign(std::istreambuf_iterator<char>(file), {});
        JET_CHECK(fixture.bytes.size() == size);
        return fixture;
    }
    JET_CHECK(false);
    return {};
}
Asset::ByteView Bytes(const Fixture& fixture) {
    return {fixture.bytes.data(), fixture.bytes.size()};
}
void Put32(Fixture& fixture, std::size_t offset, std::uint32_t value) {
    for (unsigned index = 0; index < 4; ++index) {
        fixture.bytes.at(offset + index) = static_cast<std::uint8_t>(value >> (index * 8));
    }
}
void Put64(Fixture& fixture, std::size_t offset, std::uint64_t value) {
    for (unsigned index = 0; index < 8; ++index) {
        fixture.bytes.at(offset + index) = static_cast<std::uint8_t>(value >> (index * 8));
    }
}
void Rehash(Fixture& fixture) {
    fixture.expected.digest = Asset::ComputeSha256(Bytes(fixture));
}
void Reject(const Fixture& fixture, const char* stage, Asset::CookedValidationLimits limits = {}) {
    Asset::CookedPayloadView output;
    output.chunkCount = 57;
    output.descriptor.byteSize = 123;
    const auto result =
        Asset::ValidateCookedPayload(Bytes(fixture), fixture.expected, limits, output);
    JET_CHECK(!result);
    JET_CHECK(result.Stage() == stage);
    JET_CHECK(output.chunkCount == 57);
    JET_CHECK(output.descriptor.byteSize == 123);
}
}

JET_TEST("Asset UUID and content key parsing preserve output on malformed input") {
    Asset::AssetId id;
    JET_CHECK(Asset::TryParseAssetId("71b70d5a-30b8-49dc-bb48-97cc3c300001", id));
    const auto original = id;
    for (const char* invalid :
         {"", "00000000-0000-0000-0000-000000000000", "71b70d5a30b849dcbb4897cc3c300001",
          "71b70d5a-30b8-49dc-bb48-97cc3c30000z"}) {
        JET_CHECK(!Asset::TryParseAssetId(invalid, id));
        JET_CHECK(id == original);
    }
    JET_CHECK(Asset::ToString(id) == "71b70d5a-30b8-49dc-bb48-97cc3c300001");
}
JET_TEST("Asset SHA256 matches independent empty and abc vectors") {
    JET_CHECK(Asset::ToString(Asset::ComputeSha256({nullptr, 0})) ==
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    const std::uint8_t input[] = {'a', 'b', 'c'};
    JET_CHECK(Asset::ToString(Asset::ComputeSha256({input, 3})) ==
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}
JET_TEST("Both independently authored fixture projects validate mesh texture and material") {
    for (const char* name :
         {"Sandbox/mesh.jec", "Sandbox/texture.jec", "Sandbox/material.jec", "FixtureAlt/mesh.jec",
          "FixtureAlt/texture.jec", "FixtureAlt/material.jec"}) {
        const auto fixture = Load(name);
        Asset::CookedPayloadView output;
        JET_CHECK(Asset::ValidateCookedPayload(Bytes(fixture), fixture.expected, {}, output));
        JET_CHECK(output.descriptor.id == fixture.expected.id);
        JET_CHECK(output.bytes.data == fixture.bytes.data());
        JET_CHECK(output.chunkCount > 0);
    }
}
JET_TEST("Cooked schema kind identity and reserved header values reject explicitly") {
    for (int kind = 0; kind < 5; ++kind) {
        auto fixture = Load("Sandbox/mesh.jec");
        if (kind == 0) {
            fixture.bytes[0] ^= 1;
        }
        if (kind == 1) {
            Put32(fixture, 8, 2);
        }
        if (kind == 2) {
            Put32(fixture, 84, 999);
        }
        if (kind == 3) {
            fixture.bytes[16] ^= 1;
        }
        if (kind == 4) {
            fixture.bytes[88] = 1;
        }
        Reject(fixture, "Asset.Cooked.Header");
    }
}
JET_TEST("Cooked full file digest is distinct from input ContentKey and detects byte corruption") {
    auto fixture = Load("Sandbox/texture.jec");
    JET_CHECK(fixture.expected.key != fixture.expected.digest);
    fixture.bytes.back() ^= 1;
    Reject(fixture, "Asset.Cooked.Hash");
    Asset::CookedPayloadView output;
    JET_CHECK(Asset::ValidateCookedPayload(Bytes(fixture), fixture.expected, {}, output).Code() ==
              Core::RuntimeResultCode::DataInvalid);
}
JET_TEST("Cooked chunk tables reject truncation overflow and overlap before allocation") {
    for (int kind = 0; kind < 5; ++kind) {
        auto fixture = Load("Sandbox/mesh.jec");
        if (kind == 0) {
            fixture.bytes.resize(30);
            fixture.expected.byteSize = 30;
        }
        if (kind == 1) {
            Put32(fixture, 80, 0xffffffffU);
        }
        if (kind == 2) {
            Put64(fixture, 104, UINT64_MAX - 3);
        }
        if (kind == 3) {
            Put64(fixture, 136, 160);
        }
        if (kind == 4) {
            Put64(fixture, 112, UINT64_MAX);
        }
        Reject(fixture, kind == 0 ? "Asset.Cooked.Header" : "Asset.Cooked.Bounds");
    }
}
JET_TEST("Cooked mesh rejects non-finite scalars invalid indices and count caps") {
    auto fixture = Load("Sandbox/mesh.jec");
    Put32(fixture, 160, 0x7fc00000U);
    Rehash(fixture);
    Reject(fixture, "Asset.Cooked.Mesh");
    fixture = Load("Sandbox/mesh.jec");
    fixture.bytes[256] = 99;
    Rehash(fixture);
    Reject(fixture, "Asset.Cooked.Mesh");
    fixture = Load("Sandbox/mesh.jec");
    Asset::CookedValidationLimits limits;
    limits.maxVertices = 2;
    Reject(fixture, "Asset.Cooked.Mesh", limits);
}
JET_TEST("Cooked texture rejects dimensions mip row lengths and unsupported formats") {
    for (int kind = 0; kind < 4; ++kind) {
        auto fixture = Load("Sandbox/texture.jec");
        if (kind == 0) {
            Put32(fixture, 160, 0);
        }
        if (kind == 1) {
            Put32(fixture, 172, 99);
        }
        if (kind == 2) {
            Put32(fixture, 152, 1);
        }
        if (kind == 3) {
            Put32(fixture, 168, 33);
        }
        Rehash(fixture);
        Reject(fixture, "Asset.Cooked.Texture");
    }
}
JET_TEST("Cooked material rejects unknown layouts and invalid texture identities") {
    auto fixture = Load("Sandbox/material.jec");
    Put64(fixture, 128, 999);
    Rehash(fixture);
    Reject(fixture, "Asset.Cooked.Material");
    fixture = Load("Sandbox/material.jec");
    for (std::size_t index = 176; index < 192; ++index) {
        fixture.bytes[index] = 0;
    }
    Rehash(fixture);
    Reject(fixture, "Asset.Cooked.Material");
}
JET_TEST("Cooked admission rejects oversize payloads and nonportable package paths") {
    auto fixture = Load("Sandbox/mesh.jec");
    Asset::CookedValidationLimits limits;
    limits.maxPayloadBytes = 16;
    Reject(fixture, "Asset.Cooked.Header", limits);
    for (const char* path :
         {"", "/root/file", "C:/file", "../file", "a/../file", "a//b", "a/./b", "a\\b", "a/"}) {
        JET_CHECK(!Asset::IsPortableCookedPath(path));
    }
    JET_CHECK(Asset::IsPortableCookedPath("Cooked/71b70d5a/payload.jec"));
}

JET_TEST("Cooked mesh accepts 48B PBR vertices and legacy 32B fallback") {
    // Legacy 32B mesh fixture still validates
    auto legacy = Load("Sandbox/mesh.jec");
    Asset::CookedPayloadView legacyView{};
    JET_CHECK(Asset::ValidateCookedPayload({legacy.bytes.data(), legacy.bytes.size()},
                                           legacy.expected, {}, legacyView));
    JET_CHECK(legacyView.chunks[0].stride == 32);

    // Build synthetic 48B JETCOOK1 mesh (3 vertices * 48B = 144B, 3 u16 indices = 6B)
    Fixture f{};
    f.expected.id.bytes.fill(0x11);
    f.expected.key.bytes.fill(0x22);
    f.expected.kind = Asset::AssetKind::Mesh;
    const std::size_t headerAndTable = 96 + 2 * 32; // 160
    const std::size_t vBytes = 3 * 48;              // 144
    const std::size_t iBytes = 3 * 2;               // 6
    f.bytes.assign(headerAndTable + vBytes + iBytes, 0);
    std::memcpy(f.bytes.data(), "JETCOOK1", 8);
    Put32(f, 8, 1);
    Put32(f, 12, 96);
    std::copy(f.expected.id.bytes.begin(), f.expected.id.bytes.end(), f.bytes.begin() + 16);
    std::copy(f.expected.key.bytes.begin(), f.expected.key.bytes.end(), f.bytes.begin() + 32);
    Put64(f, 64, f.bytes.size());
    Put64(f, 72, 96);
    Put32(f, 80, 2);
    Put32(f, 84, static_cast<std::uint32_t>(Asset::AssetKind::Mesh));
    // Chunk 0: vertices (tag=1, count=3, offset=160, length=144, stride=48)
    Put32(f, 96, 1);
    Put32(f, 100, 3);
    Put64(f, 104, headerAndTable);
    Put64(f, 112, vBytes);
    Put32(f, 120, 48);
    // Chunk 1: indices (tag=2, count=3, offset=304, length=6, stride=2)
    Put32(f, 128, 2);
    Put32(f, 132, 3);
    Put64(f, 136, headerAndTable + vBytes);
    Put64(f, 144, iBytes);
    Put32(f, 152, 2);
    // Indices: 0, 1, 2
    f.bytes[headerAndTable + vBytes + 2] = 1;
    f.bytes[headerAndTable + vBytes + 4] = 2;
    f.expected.byteSize = f.bytes.size();
    Rehash(f);

    Asset::CookedPayloadView view48{};
    JET_CHECK(
        Asset::ValidateCookedPayload({f.bytes.data(), f.bytes.size()}, f.expected, {}, view48));
    JET_CHECK(view48.chunks[0].stride == 48);

    // Non-finite tangent float in 48B vertex must be rejected
    Put32(f, headerAndTable + 24, 0x7fc00000U);
    Rehash(f);
    Reject(f, "Asset.Cooked.Mesh");
}

JET_TEST("Cooked material v2 decodes 5 PBR maps DEPS alphaCutoff doubleSided and v1 fallback") {
    // Legacy v1 material decodes cleanly via DecodeCookedMaterial
    auto legacy = Load("Sandbox/material.jec");
    Asset::CookedPayloadView legacyView{};
    JET_CHECK(Asset::ValidateCookedPayload({legacy.bytes.data(), legacy.bytes.size()},
                                           legacy.expected, {}, legacyView));
    Asset::CookedMaterialDesc legacyDesc{};
    JET_CHECK(Asset::DecodeCookedMaterial(legacyView, legacyDesc));
    JET_CHECK(legacyDesc.version == 1);
    JET_CHECK(legacyDesc.templateKind == Asset::MaterialTemplateKind::UnlitTextured);
    JET_CHECK(legacyDesc.textureMask == 1u);
    JET_CHECK(legacyDesc.textures[0].IsValid());

    // Build Material v2 (StandardPbrMasked, doubleSided=true, alphaCutoff=0.35, all 5 maps + DEPS)
    Fixture f{};
    f.expected.id.bytes.fill(0x31);
    f.expected.key.bytes.fill(0x32);
    f.expected.kind = Asset::AssetKind::Material;
    const std::size_t headerAndTable = 96 + 2 * 32;              // 160
    const std::size_t matLen = Asset::kCookedMaterialV2ByteSize; // 176
    const std::size_t depsLen = 5 * 48;                          // 240
    f.bytes.assign(headerAndTable + matLen + depsLen, 0);
    std::memcpy(f.bytes.data(), "JETCOOK1", 8);
    Put32(f, 8, 1);
    Put32(f, 12, 96);
    std::copy(f.expected.id.bytes.begin(), f.expected.id.bytes.end(), f.bytes.begin() + 16);
    std::copy(f.expected.key.bytes.begin(), f.expected.key.bytes.end(), f.bytes.begin() + 32);
    Put64(f, 64, f.bytes.size());
    Put64(f, 72, 96);
    Put32(f, 80, 2);
    Put32(f, 84, static_cast<std::uint32_t>(Asset::AssetKind::Material));
    // Chunk 0: Material v2
    Put32(f, 96, 5);
    Put32(f, 100, 1);
    Put64(f, 104, headerAndTable);
    Put64(f, 112, matLen);
    Put32(f, 120, 0);
    // Chunk 1: DEPS (5 entries * 48B)
    Put32(f, 128, Asset::kChunkTagDeps);
    Put32(f, 132, 5);
    Put64(f, 136, headerAndTable + matLen);
    Put64(f, 144, depsLen);
    Put32(f, 152, 48);

    auto putFloat = [&](std::size_t offset, float value) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, 4);
        Put32(f, offset, bits);
    };
    std::memcpy(f.bytes.data() + headerAndTable, "JMAT", 4);
    f.bytes[headerAndTable + 4] = 2; // version = 2
    f.bytes[headerAndTable + 5] = 0;
    f.bytes[headerAndTable + 6] =
        static_cast<std::uint8_t>(Asset::MaterialTemplateKind::StandardPbrMasked);
    f.bytes[headerAndTable + 7] = 1; // doubleSided = true
    Put32(f, headerAndTable + 8, Asset::kMaterialTextureMaskAll);
    Put32(f, headerAndTable + 12, 0);
    std::fill_n(f.bytes.begin() + headerAndTable + 16, 32, static_cast<std::uint8_t>(0x44));
    putFloat(headerAndTable + 48, 0.8f);
    putFloat(headerAndTable + 52, 0.7f);
    putFloat(headerAndTable + 56, 0.6f);
    putFloat(headerAndTable + 60, 1.0f);
    putFloat(headerAndTable + 64, 0.1f);
    putFloat(headerAndTable + 68, 0.2f);
    putFloat(headerAndTable + 72, 0.3f);
    putFloat(headerAndTable + 76, 0.9f);  // metallic
    putFloat(headerAndTable + 80, 0.25f); // roughness
    putFloat(headerAndTable + 84, 1.2f);  // normalScale
    putFloat(headerAndTable + 88, 0.85f); // occlusionStrength
    putFloat(headerAndTable + 92, 0.35f); // alphaCutoff

    for (std::size_t slot = 0; slot < 5; ++slot) {
        const auto byteVal = static_cast<std::uint8_t>(0x50 + slot);
        std::fill_n(f.bytes.begin() + headerAndTable + 96 + slot * 16, 16, byteVal);
        // DEPS sorted ascending (0x50..0x54)
        std::fill_n(f.bytes.begin() + headerAndTable + matLen + slot * 48, 16, byteVal);
        std::fill_n(f.bytes.begin() + headerAndTable + matLen + slot * 48 + 16, 32,
                    static_cast<std::uint8_t>(0x60 + slot));
    }
    f.expected.byteSize = f.bytes.size();
    Rehash(f);

    Asset::CookedPayloadView v2View{};
    JET_CHECK(
        Asset::ValidateCookedPayload({f.bytes.data(), f.bytes.size()}, f.expected, {}, v2View));
    Asset::CookedMaterialDesc v2Desc{};
    JET_CHECK(Asset::DecodeCookedMaterial(v2View, v2Desc));
    JET_CHECK(v2Desc.version == 2);
    JET_CHECK(v2Desc.templateKind == Asset::MaterialTemplateKind::StandardPbrMasked);
    JET_CHECK(v2Desc.doubleSided);
    JET_CHECK(v2Desc.textureMask == Asset::kMaterialTextureMaskAll);
    JET_CHECK(std::fabs(v2Desc.alphaCutoff - 0.35f) < 1e-6f);
    JET_CHECK(std::fabs(v2Desc.roughnessFactor - 0.25f) < 1e-6f);
    for (std::size_t slot = 0; slot < 5; ++slot) {
        JET_CHECK(v2Desc.textures[slot].bytes[0] == static_cast<std::uint8_t>(0x50 + slot));
    }

    // Corrupt DEPS mismatch -> rejected
    f.bytes[headerAndTable + matLen] = 0x99;
    Rehash(f);
    Reject(f, "Asset.Cooked.Material");
}

JET_TEST("Asset cooked environment payload validates chunks, bounds, and decodes cleanly") {
    auto MakeEnvFixture = [](std::uint32_t iblSize, std::uint32_t iblMipCount,
                             std::uint32_t skyboxSize, float intensityLux) {
        Fixture f;
        f.expected.kind = Asset::AssetKind::Environment;
        for (std::size_t i = 0; i < 16; ++i) {
            f.expected.id.bytes[i] = static_cast<std::uint8_t>(0x30 + i);
        }
        for (std::size_t i = 0; i < 32; ++i) {
            f.expected.key.bytes[i] = static_cast<std::uint8_t>(0x60 + i);
        }

        std::uint64_t iblBytes = 0;
        for (std::uint32_t m = 0; m < iblMipCount; ++m) {
            const std::uint64_t d = std::max<std::uint32_t>(1u, iblSize >> m);
            iblBytes += 6ULL * d * d * 4ULL;
        }
        const std::uint64_t skyBytes = 6ULL * skyboxSize * skyboxSize * 4ULL;

        const std::size_t headerAndTable = 96 + 4 * 32;
        const std::size_t infoOff = headerAndTable;
        const std::size_t shOff = infoOff + Asset::kCookedEnvInfoByteSize;
        const std::size_t iblOff = shOff + Asset::kCookedEnvSh3ByteSize;
        const std::size_t skyOff = iblOff + static_cast<std::size_t>(iblBytes);
        const std::size_t totalSize = skyOff + static_cast<std::size_t>(skyBytes);
        f.bytes.assign(totalSize, 0);

        std::memcpy(f.bytes.data(), "JETCOOK3", 8);
        Put32(f, 8, Asset::kCookedEnvelopeVersion3);
        Put32(f, 12, 96);
        std::memcpy(f.bytes.data() + 16, f.expected.id.bytes.data(), 16);
        std::memcpy(f.bytes.data() + 32, f.expected.key.bytes.data(), 32);
        Put64(f, 64, totalSize);
        Put64(f, 72, 96);
        Put32(f, 80, 4);
        Put32(f, 84, static_cast<std::uint32_t>(Asset::AssetKind::Environment));
        Put64(f, 88, 0);

        auto WriteChunk = [&](std::size_t idx, std::uint32_t tag, std::uint32_t count,
                              std::uint64_t off, std::uint64_t len, std::uint32_t stride,
                              std::uint32_t aux) {
            const std::size_t base = 96 + idx * 32;
            Put32(f, base, tag);
            Put32(f, base + 4, count);
            Put64(f, base + 8, off);
            Put64(f, base + 16, len);
            Put32(f, base + 24, stride);
            Put32(f, base + 28, aux);
        };
        WriteChunk(0, Asset::kChunkTagEnvInfo, 1, infoOff, Asset::kCookedEnvInfoByteSize,
                   Asset::kCookedEnvInfoByteSize, 0);
        WriteChunk(1, Asset::kChunkTagEnvSh3, Asset::kCookedEnvSh3Count, shOff,
                   Asset::kCookedEnvSh3ByteSize, 12, 0);
        WriteChunk(2, Asset::kChunkTagEnvIblMips, iblMipCount * 6u, iblOff, iblBytes, 4, iblSize);
        WriteChunk(3, Asset::kChunkTagEnvSkybox, 6u, skyOff, skyBytes, 4, skyboxSize);

        auto PutFloat = [&](std::size_t off, float v) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &v, sizeof(bits));
            Put32(f, off, bits);
        };
        Put32(f, infoOff + 0, Asset::kCookedEnvFormatR11G11B10F);
        Put32(f, infoOff + 4, iblSize);
        Put32(f, infoOff + 8, iblMipCount);
        Put32(f, infoOff + 12, skyboxSize);
        PutFloat(infoOff + 16, intensityLux);
        Put32(f, infoOff + 20, 0);

        for (std::size_t i = 0; i < 9; ++i) {
            PutFloat(shOff + (i * 3 + 0) * 4, 0.1f * static_cast<float>(i + 1));
            PutFloat(shOff + (i * 3 + 1) * 4, 0.2f * static_cast<float>(i + 1));
            PutFloat(shOff + (i * 3 + 2) * 4, 0.3f * static_cast<float>(i + 1));
        }
        f.bytes[iblOff] = 0xAB;
        f.bytes[skyOff] = 0xCD;

        f.expected.byteSize = totalSize;
        Rehash(f);
        return f;
    };

    // Happy path
    Fixture valid = MakeEnvFixture(16, 5, 32, 30000.0f);
    Asset::CookedPayloadView view{};
    JET_CHECK(Asset::ValidateCookedPayload(Bytes(valid), valid.expected, {}, view));
    Asset::CookedEnvironmentDesc desc{};
    JET_CHECK(Asset::DecodeCookedEnvironment(view, desc));
    JET_CHECK(desc.format == Asset::kCookedEnvFormatR11G11B10F);
    JET_CHECK(desc.iblSize == 16);
    JET_CHECK(desc.iblMipCount == 5);
    JET_CHECK(desc.skyboxSize == 32);
    JET_CHECK(std::fabs(desc.defaultIntensityLux - 30000.0f) < 1e-4f);
    JET_CHECK(std::fabs(desc.sh3Irradiance[0][0] - 0.1f) < 1e-6f);
    JET_CHECK(std::fabs(desc.sh3Irradiance[8][2] - 2.7f) < 1e-5f);
    JET_CHECK(desc.iblMips.data != nullptr && desc.iblMips.data[0] == 0xAB);
    JET_CHECK(desc.skybox.data != nullptr && desc.skybox.data[0] == 0xCD);

    const std::size_t infoOff = 96 + 4 * 32;
    const std::size_t shOff = infoOff + Asset::kCookedEnvInfoByteSize;

    // Bad format
    {
        Fixture bad = valid;
        Put32(bad, infoOff + 0, 99);
        Rehash(bad);
        Reject(bad, "Asset.Cooked.Environment");
    }
    // Non-power-of-two iblSize
    {
        Fixture bad = valid;
        Put32(bad, infoOff + 4, 24);
        Rehash(bad);
        Reject(bad, "Asset.Cooked.Environment");
    }
    // Excessive mip count
    {
        Fixture bad = valid;
        Put32(bad, infoOff + 8, 6);
        Rehash(bad);
        Reject(bad, "Asset.Cooked.Environment");
    }
    // Non-zero flags
    {
        Fixture bad = valid;
        Put32(bad, infoOff + 20, 1);
        Rehash(bad);
        Reject(bad, "Asset.Cooked.Environment");
    }
    // Negative intensity
    {
        Fixture bad = valid;
        float neg = -1.0f;
        std::uint32_t bits = 0;
        std::memcpy(&bits, &neg, sizeof(bits));
        Put32(bad, infoOff + 16, bits);
        Rehash(bad);
        Reject(bad, "Asset.Cooked.Environment");
    }
    // NaN in SH3
    {
        Fixture bad = valid;
        const float nan = std::numeric_limits<float>::quiet_NaN();
        std::uint32_t bits = 0;
        std::memcpy(&bits, &nan, sizeof(bits));
        Put32(bad, shOff + 8, bits);
        Rehash(bad);
        Reject(bad, "Asset.Cooked.Environment");
    }
    // Reject Environment in JETCOOK1
    {
        Fixture bad = valid;
        std::memcpy(bad.bytes.data(), "JETCOOK1", 8);
        Put32(bad, 8, 1);
        Rehash(bad);
        Reject(bad, "Asset.Cooked.Header");
    }
}
