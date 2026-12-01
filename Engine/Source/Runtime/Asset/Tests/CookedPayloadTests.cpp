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
