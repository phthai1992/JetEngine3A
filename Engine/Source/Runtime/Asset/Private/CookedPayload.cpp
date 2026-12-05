#include "CookedPayload.h"
#include "AssetPayloadRegistry.h"
#include "MeshSections.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace JetEngine::Asset {
namespace {
std::uint16_t Read16(const std::uint8_t* bytes) noexcept {
    return static_cast<std::uint16_t>(std::uint32_t(bytes[0]) | (std::uint32_t(bytes[1]) << 8));
}
std::uint32_t Read32(const std::uint8_t* bytes) noexcept {
    return std::uint32_t(bytes[0]) | (std::uint32_t(bytes[1]) << 8) |
           (std::uint32_t(bytes[2]) << 16) | (std::uint32_t(bytes[3]) << 24);
}
float ReadFloat(const std::uint8_t* bytes) noexcept {
    const std::uint32_t bits = Read32(bytes);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}
std::uint64_t Read64(const std::uint8_t* bytes) noexcept {
    return std::uint64_t(Read32(bytes)) | (std::uint64_t(Read32(bytes + 4)) << 32);
}
Core::RuntimeResult Invalid(const char* stage) {
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, stage,
                                        "Cooked payload violates profile v1.",
                                        Core::RuntimeResultSeverity::Recoverable);
}
bool Nonzero(const std::uint8_t* bytes, std::size_t count) noexcept {
    for (std::size_t index = 0; index < count; ++index) {
        if (bytes[index]) {
            return true;
        }
    }
    return false;
}
bool ParseSlotKey(const std::uint8_t* raw, MeshSlotKey& out) noexcept {
    std::uint8_t len = 0;
    bool ended = false;
    for (std::size_t i = 0; i < out.bytes.size(); ++i) {
        const std::uint8_t c = raw[i];
        if (c == 0) {
            ended = true;
            continue;
        }
        if (ended || c < 0x21u || c > 0x7Eu) {
            return false;
        }
        out.bytes[len++] = static_cast<char>(c);
    }
    if (len == 0) {
        return false;
    }
    out.length = len;
    return true;
}
Core::RuntimeResult ParseMeshSections(const CookedPayloadView& view,
                                      MeshSectionsView* out) noexcept {
    if (!view.bytes.data || view.bytes.size < 256 || view.chunkCount != 5) {
        return Invalid("Asset.MeshSections");
    }
    const auto* header = view.bytes.data;
    if (std::memcmp(header, "JETCOOK3", 8) != 0 || Read32(header + 8) != kCookedEnvelopeVersion3 ||
        Read32(header + 12) != 96 || Read64(header + 64) != view.bytes.size ||
        Read64(header + 72) != 96 || Read32(header + 80) != 5 || Read32(header + 84) != 1 ||
        Read64(header + 88) != 0) {
        return Invalid("Asset.MeshSections");
    }
    const std::uint32_t expectedTags[5] = {1u, 2u, kChunkTagMeshSlots, kChunkTagMeshSections,
                                           kChunkTagDeps};
    std::uint64_t expectedOffset = 256;
    for (std::uint32_t i = 0; i < 5; ++i) {
        const auto& c = view.chunks[i];
        if (c.tag != expectedTags[i] || c.auxiliary != 0 || c.offset != expectedOffset ||
            c.length > view.bytes.size - expectedOffset) {
            return Invalid("Asset.MeshSections");
        }
        expectedOffset += c.length;
    }
    if (expectedOffset != view.bytes.size) {
        return Invalid("Asset.MeshSections");
    }
    const auto& vertices = view.chunks[0];
    const auto& indices = view.chunks[1];
    const auto& slotsChunk = view.chunks[2];
    const auto& sectionsChunk = view.chunks[3];
    const auto& depsChunk = view.chunks[4];
    if ((vertices.stride != 32 && vertices.stride != 48) || vertices.count < 3 ||
        vertices.length != std::uint64_t(vertices.count) * vertices.stride ||
        (indices.stride != 2 && indices.stride != 4) || indices.count == 0 ||
        indices.count % 3 != 0 || indices.length != std::uint64_t(indices.count) * indices.stride) {
        return Invalid("Asset.MeshSections");
    }
    if (slotsChunk.count == 0 || slotsChunk.count > kMaxMeshSlots || slotsChunk.stride != 80 ||
        slotsChunk.length != std::uint64_t(slotsChunk.count) * 80) {
        return Invalid("Asset.Mesh.Slots");
    }
    if (sectionsChunk.count == 0 || sectionsChunk.count > kMaxMeshSections ||
        sectionsChunk.stride != 16 ||
        sectionsChunk.length != std::uint64_t(sectionsChunk.count) * 16) {
        return Invalid("Asset.Mesh.Sections");
    }
    if (depsChunk.count > kMaxMeshSlots || depsChunk.stride != 48 ||
        depsChunk.length != std::uint64_t(depsChunk.count) * 48) {
        return Invalid("Asset.Cooked.Deps");
    }
    MeshSectionsView result{};
    result.assetId = view.descriptor.id;
    result.contentKey = view.descriptor.key;
    result.digest = view.descriptor.digest;
    result.layoutRevision = kJetCook3MeshLayoutVersion;
    result.vertexCount = vertices.count;
    result.vertexStride = vertices.stride;
    result.indexCount = indices.count;
    result.indexStride = indices.stride;
    result.slotCount = slotsChunk.count;
    result.sectionCount = sectionsChunk.count;
    std::array<AssetId, kMaxMeshSlots> expectedDeps{};
    std::uint32_t expectedDepCount = 0;
    for (std::uint32_t i = 0; i < slotsChunk.count; ++i) {
        const auto* row = view.bytes.data + slotsChunk.offset + std::uint64_t(i) * 80;
        if (!ParseSlotKey(row, result.slots[i].key)) {
            return Invalid("Asset.Mesh.Slots");
        }
        if (i > 0 && !(result.slots[i - 1].key < result.slots[i].key)) {
            return Invalid("Asset.Mesh.Slots");
        }
        std::copy_n(row + 64, 16, result.slots[i].defaultMaterial.bytes.begin());
        if (result.slots[i].defaultMaterial.IsValid()) {
            expectedDeps[expectedDepCount++] = result.slots[i].defaultMaterial;
        }
    }
    std::uint32_t cursor = 0;
    for (std::uint32_t i = 0; i < sectionsChunk.count; ++i) {
        const auto* row = view.bytes.data + sectionsChunk.offset + std::uint64_t(i) * 16;
        auto& sec = result.sections[i];
        sec.firstIndex = Read32(row);
        sec.indexCount = Read32(row + 4);
        sec.slotIndex = Read32(row + 8);
        const auto reserved0 = Read32(row + 12);
        if (reserved0 != 0 || sec.firstIndex != cursor || sec.indexCount == 0 ||
            sec.indexCount % 3 != 0 || sec.indexCount > indices.count - cursor ||
            sec.slotIndex >= slotsChunk.count ||
            !result.slots[sec.slotIndex].defaultMaterial.IsValid()) {
            return Invalid("Asset.Mesh.Sections");
        }
        cursor += sec.indexCount;
        result.usedSlotMask |= (1u << sec.slotIndex);
    }
    if (cursor != indices.count) {
        return Invalid("Asset.Mesh.Sections");
    }
    std::sort(expectedDeps.begin(), expectedDeps.begin() + expectedDepCount,
              [](const AssetId& a, const AssetId& b) { return a.bytes < b.bytes; });
    const auto uniqueEnd =
        std::unique(expectedDeps.begin(), expectedDeps.begin() + expectedDepCount);
    const auto uniqueExpectedCount = static_cast<std::uint32_t>(uniqueEnd - expectedDeps.begin());
    if (depsChunk.count != uniqueExpectedCount) {
        return Invalid("Asset.Cooked.Deps");
    }
    for (std::uint32_t i = 0; i < depsChunk.count; ++i) {
        const auto* row = view.bytes.data + depsChunk.offset + std::uint64_t(i) * 48;
        AssetId depId{};
        ContentKey depKey{};
        std::copy_n(row, 16, depId.bytes.begin());
        std::copy_n(row + 16, 32, depKey.bytes.begin());
        if (!depId.IsValid() || !depKey.IsValid() || !(depId == expectedDeps[i]) ||
            (i > 0 && !(result.dependencyMaterials[i - 1].bytes < depId.bytes))) {
            return Invalid("Asset.Cooked.Deps");
        }
        result.dependencyMaterials[i] = depId;
    }
    result.dependencyMaterialCount = depsChunk.count;
    if (out) {
        *out = result;
    }
    return Core::RuntimeResult::Success();
}
bool Mesh(const CookedPayloadView& view, const CookedValidationLimits& limits) noexcept {
    if (view.chunkCount != 2 && view.chunkCount != 5) {
        return false;
    }
    const auto& vertices = view.chunks[0];
    const auto& indices = view.chunks[1];
    if (vertices.tag != 1 || (vertices.stride != 32 && vertices.stride != 48) ||
        vertices.auxiliary != 0 || vertices.count < 3 || vertices.count > limits.maxVertices ||
        vertices.length != std::uint64_t(vertices.count) * vertices.stride || indices.tag != 2 ||
        (indices.stride != 2 && indices.stride != 4) || indices.auxiliary != 0 ||
        indices.count == 0 || indices.count % 3 != 0 || indices.count > limits.maxIndices ||
        indices.length != std::uint64_t(indices.count) * indices.stride) {
        return false;
    }
    static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559,
                  "v1 requires IEEE754 float32.");
    for (std::uint64_t offset = 0; offset < vertices.length; offset += 4) {
        const auto bits = Read32(view.bytes.data + vertices.offset + offset);
        float scalar = 0;
        std::memcpy(&scalar, &bits, sizeof(scalar));
        if (!std::isfinite(scalar)) {
            return false;
        }
    }
    for (std::uint32_t index = 0; index < indices.count; ++index) {
        const auto* bytes =
            view.bytes.data + indices.offset + std::uint64_t(index) * indices.stride;
        const auto value = indices.stride == 2
                               ? std::uint32_t(bytes[0]) | (std::uint32_t(bytes[1]) << 8)
                               : Read32(bytes);
        if (value >= vertices.count) {
            return false;
        }
    }
    if (view.chunkCount == 5 && !ParseMeshSections(view, nullptr)) {
        return false;
    }
    return true;
}
bool Texture(const CookedPayloadView& view, const CookedValidationLimits& limits) noexcept {
    if (view.chunkCount < 2) {
        return false;
    }
    const auto& metadata = view.chunks[0];
    if (metadata.tag != 4 || metadata.count != 1 || metadata.length != 32 ||
        metadata.stride != 32 || metadata.auxiliary != 0) {
        return false;
    }
    const auto* bytes = view.bytes.data + metadata.offset;
    const auto width = Read32(bytes), height = Read32(bytes + 4), mips = Read32(bytes + 8);
    if (width == 0 || height == 0 || width > limits.maxTextureDimension ||
        height > limits.maxTextureDimension || mips == 0 || mips > 32 || Read32(bytes + 12) != 1 ||
        Read32(bytes + 16) > 1 || Read32(bytes + 20) != 0 || Read32(bytes + 24) != 0 ||
        Read32(bytes + 28) != 0) {
        return false;
    }
    std::uint32_t maximumMips = 1;
    for (auto dimension = std::max(width, height); dimension > 1; dimension >>= 1) {
        ++maximumMips;
    }
    if (mips > maximumMips || view.chunkCount != mips + 1) {
        return false;
    }
    for (std::uint32_t level = 0; level < mips; ++level) {
        const auto& mip = view.chunks[level + 1];
        const auto mipWidth = std::max(width >> level, 1U),
                   mipHeight = std::max(height >> level, 1U);
        if (mip.tag != 3 || mip.auxiliary != level || mip.count != mipHeight ||
            mip.stride < std::uint64_t(mipWidth) * 4 ||
            mip.length != std::uint64_t(mip.stride) * mipHeight) {
            return false;
        }
    }
    return true;
}
bool ParseMaterial(const CookedPayloadView& view, CookedMaterialDesc* out) noexcept {
    if (view.chunkCount != 1 && view.chunkCount != 2) {
        return false;
    }
    const auto& material = view.chunks[0];
    if (material.tag != 5 || material.count != 1 || material.stride != 0 ||
        material.auxiliary != 0 || material.length < 48) {
        return false;
    }
    const auto* bytes = view.bytes.data + material.offset;
    if (std::memcmp(bytes, "JMAT", 4) == 0) {
        if (view.chunkCount != 2 || material.length != kCookedMaterialV2ByteSize) {
            return false;
        }
        const std::uint16_t version = Read16(bytes + 4);
        const std::uint8_t templateKind = bytes[6];
        const std::uint8_t doubleSided = bytes[7];
        const std::uint32_t textureMask = Read32(bytes + 8);
        const std::uint32_t reserved = Read32(bytes + 12);
        if (version != kCookedMaterialV2Version || templateKind < 1 || templateKind > 5 ||
            doubleSided > 1 || (textureMask & ~kMaterialTextureMaskAll) != 0 || reserved != 0) {
            return false;
        }
        if (templateKind == static_cast<std::uint8_t>(MaterialTemplateKind::UnlitColor) &&
            textureMask != 0u) {
            return false;
        }
        if (templateKind == static_cast<std::uint8_t>(MaterialTemplateKind::UnlitTextured) &&
            textureMask != 1u) {
            return false;
        }
        CookedMaterialDesc desc{};
        desc.version = kCookedMaterialV2Version;
        desc.templateKind = static_cast<MaterialTemplateKind>(templateKind);
        desc.doubleSided = doubleSided != 0;
        std::copy_n(bytes + 16, 32, desc.templateKey.bytes.begin());
        if (!desc.templateKey.IsValid()) {
            return false;
        }
        for (std::size_t i = 0; i < 4; ++i) {
            desc.baseColorFactor[i] = ReadFloat(bytes + 48 + i * 4);
            if (!std::isfinite(desc.baseColorFactor[i])) {
                return false;
            }
        }
        for (std::size_t i = 0; i < 3; ++i) {
            desc.emissiveFactor[i] = ReadFloat(bytes + 64 + i * 4);
            if (!std::isfinite(desc.emissiveFactor[i])) {
                return false;
            }
        }
        desc.metallicFactor = ReadFloat(bytes + 76);
        desc.roughnessFactor = ReadFloat(bytes + 80);
        desc.normalScale = ReadFloat(bytes + 84);
        desc.occlusionStrength = ReadFloat(bytes + 88);
        desc.alphaCutoff = ReadFloat(bytes + 92);
        if (!std::isfinite(desc.metallicFactor) || !std::isfinite(desc.roughnessFactor) ||
            !std::isfinite(desc.normalScale) || !std::isfinite(desc.occlusionStrength) ||
            !std::isfinite(desc.alphaCutoff) || desc.metallicFactor < 0.0f ||
            desc.metallicFactor > 1.0f || desc.roughnessFactor < 0.0f ||
            desc.roughnessFactor > 1.0f || desc.normalScale < 0.0f ||
            desc.occlusionStrength < 0.0f || desc.occlusionStrength > 1.0f ||
            desc.alphaCutoff < 0.0f || desc.alphaCutoff > 1.0f) {
            return false;
        }
        desc.textureMask = textureMask;
        std::array<AssetId, kCookedMaterialTextureSlots> expectedDeps{};
        std::size_t expectedDepCount = 0;
        for (std::size_t slot = 0; slot < kCookedMaterialTextureSlots; ++slot) {
            std::copy_n(bytes + 96 + slot * 16, 16, desc.textures[slot].bytes.begin());
            const bool present = (textureMask & (1u << slot)) != 0u;
            if (present) {
                if (!desc.textures[slot].IsValid()) {
                    return false;
                }
                expectedDeps[expectedDepCount++] = desc.textures[slot];
            } else if (desc.textures[slot].IsValid()) {
                return false;
            }
        }
        std::sort(expectedDeps.begin(), expectedDeps.begin() + expectedDepCount,
                  [](const AssetId& a, const AssetId& b) { return a.bytes < b.bytes; });
        const auto uniqueEnd =
            std::unique(expectedDeps.begin(), expectedDeps.begin() + expectedDepCount);
        expectedDepCount = static_cast<std::size_t>(uniqueEnd - expectedDeps.begin());

        const auto& depsChunk = view.chunks[1];
        if (depsChunk.tag != kChunkTagDeps || depsChunk.stride != 48 || depsChunk.auxiliary != 0 ||
            depsChunk.count != expectedDepCount ||
            depsChunk.length != std::uint64_t(depsChunk.count) * 48) {
            return false;
        }
        for (std::uint32_t i = 0; i < depsChunk.count; ++i) {
            const auto* raw = view.bytes.data + depsChunk.offset + std::uint64_t(i) * 48;
            AssetId depId{};
            ContentKey depKey{};
            std::copy_n(raw, 16, depId.bytes.begin());
            std::copy_n(raw + 16, 32, depKey.bytes.begin());
            if (!depId.IsValid() || !depKey.IsValid() || !(depId == expectedDeps[i])) {
                return false;
            }
        }
        if (out) {
            *out = desc;
        }
        return true;
    }

    // Legacy Material v1 fallback
    if (view.chunkCount != 1) {
        return false;
    }
    const auto layout = Read64(bytes);
    const auto variant = Read32(bytes + 8), textures = Read32(bytes + 12);
    if (!((layout == 1 && variant == 1 && textures == 0) ||
          (layout == 2 && variant == 2 && textures == 1)) ||
        material.length != 48 + std::uint64_t(textures) * 16 || !Nonzero(bytes + 16, 32)) {
        return false;
    }
    if (textures != 0 && !Nonzero(bytes + 48, 16)) {
        return false;
    }
    if (out) {
        CookedMaterialDesc desc{};
        desc.version = 1;
        desc.templateKind = (variant == 2) ? MaterialTemplateKind::UnlitTextured
                                           : MaterialTemplateKind::UnlitColor;
        std::copy_n(bytes + 16, 32, desc.templateKey.bytes.begin());
        if (textures == 1) {
            desc.textureMask = 1u;
            std::copy_n(bytes + 48, 16, desc.textures[0].bytes.begin());
        }
        *out = desc;
    }
    return true;
}
bool Material(const CookedPayloadView& view) noexcept {
    return ParseMaterial(view, nullptr);
}

bool Utf8(const std::uint8_t* p, std::size_t size) noexcept {
    for (std::size_t i = 0; i < size;) {
        auto c = p[i++];
        if (c < 128)
            continue;
        unsigned remaining = 0;
        std::uint32_t code = 0, minimum = 0;
        if (c >= 0xc2 && c <= 0xdf) {
            remaining = 1;
            code = c & 31;
            minimum = 128;
        } else if (c >= 0xe0 && c <= 0xef) {
            remaining = 2;
            code = c & 15;
            minimum = 2048;
        } else if (c >= 0xf0 && c <= 0xf4) {
            remaining = 3;
            code = c & 7;
            minimum = 65536;
        } else
            return false;
        if (remaining > size - i)
            return false;
        while (remaining--) {
            if ((p[i] & 0xc0) != 0x80)
                return false;
            code = (code << 6) | (p[i++] & 63);
        }
        if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff))
            return false;
    }
    return true;
}
struct ValueCursor {
    const std::uint8_t* p;
    std::size_t left;
    std::uint32_t nodes = 0;
    bool Take(std::size_t n) {
        if (n > left)
            return false;
        p += n;
        left -= n;
        return true;
    }
    bool Count(std::uint32_t& n) {
        if (left < 4)
            return false;
        n = Read32(p);
        return Take(4);
    }
    bool Text(std::size_t cap, const std::uint8_t*& text, std::uint32_t& n) {
        if (!Count(n) || n > cap || n > left || !Utf8(p, n))
            return false;
        text = p;
        return Take(n);
    }
    bool Value(unsigned depth) {
        if (depth > 16 || ++nodes > 131072 || !left)
            return false;
        auto tag = *p;
        if (!Take(1))
            return false;
        if (tag == 1) {
            if (!left || *p > 1)
                return false;
            return Take(1);
        }
        if (tag == 2)
            return Take(8);
        if (tag == 3) {
            if (left < 8)
                return false;
            auto bits = Read64(p);
            double value = 0;
            static_assert(sizeof(double) == 8, "binary64 wire");
            std::memcpy(&value, &bits, 8);
            return std::isfinite(value) && Take(8);
        }
        if (tag == 4) {
            const std::uint8_t* text;
            std::uint32_t n;
            return Text(4096, text, n);
        }
        if (tag != 5 && tag != 6)
            return false;
        std::uint32_t count;
        if (!Count(count) || count > 131072)
            return false;
        const std::uint8_t* previous = nullptr;
        std::uint32_t previousSize = 0;
        for (std::uint32_t i = 0; i < count; ++i) {
            if (tag == 6) {
                const std::uint8_t* key;
                std::uint32_t size;
                if (!Text(64, key, size))
                    return false;
                if (previous) {
                    const auto order = std::memcmp(previous, key, std::min(previousSize, size));
                    if (order > 0 || (order == 0 && previousSize >= size))
                        return false;
                }
                previous = key;
                previousSize = size;
            }
            if (!Value(depth + 1))
                return false;
        }
        return true;
    }
};
bool Document(const CookedPayloadView& view) noexcept {
    if (view.bytes.size > 1024 * 1024 || view.chunkCount != 2)
        return false;
    const auto& body = view.chunks[0];
    const auto& deps = view.chunks[1];
    if (body.tag != 0x4c415644 || body.count != 1 || body.offset != 160 || !body.length ||
        body.stride || body.auxiliary != 1 || deps.tag != 0x53504544 || deps.count > 64 ||
        deps.stride != 48 || deps.auxiliary || deps.length != std::uint64_t(deps.count) * 48 ||
        deps.offset != body.offset + body.length || deps.offset + deps.length != view.bytes.size)
        return false;
    for (std::uint32_t i = 0; i < deps.count; ++i) {
        const auto* row = view.bytes.data + deps.offset + 48 * i;
        if (!Nonzero(row, 16) || !Nonzero(row + 16, 32))
            return false;
        if (i && std::memcmp(row - 48, row, 16) >= 0)
            return false;
    }
    ValueCursor cursor{view.bytes.data + body.offset, static_cast<std::size_t>(body.length)};
    return cursor.Value(1) && cursor.left == 0;
}
std::uint32_t Rotate(std::uint32_t value, unsigned amount) noexcept {
    return (value >> amount) | (value << (32 - amount));
}
void ShaBlock(const std::uint8_t* block, std::uint32_t (&state)[8]) noexcept {
    constexpr std::uint32_t constants[64] = {
        0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U,
        0xab1c5ed5U, 0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU,
        0x9bdc06a7U, 0xc19bf174U, 0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU,
        0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU, 0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
        0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U, 0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU,
        0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U, 0xa2bfe8a1U, 0xa81a664bU,
        0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U, 0x19a4c116U,
        0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
        0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U,
        0xc67178f2U};
    std::uint32_t words[64]{};
    for (unsigned index = 0; index < 16; ++index) {
        const auto* bytes = block + index * 4;
        words[index] = (std::uint32_t(bytes[0]) << 24) | (std::uint32_t(bytes[1]) << 16) |
                       (std::uint32_t(bytes[2]) << 8) | bytes[3];
    }
    for (unsigned index = 16; index < 64; ++index) {
        const auto a = words[index - 15], b = words[index - 2];
        words[index] = words[index - 16] + (Rotate(a, 7) ^ Rotate(a, 18) ^ (a >> 3)) +
                       words[index - 7] + (Rotate(b, 17) ^ Rotate(b, 19) ^ (b >> 10));
    }
    auto a = state[0], b = state[1], c = state[2], d = state[3], e = state[4], f = state[5],
         g = state[6], h = state[7];
    for (unsigned index = 0; index < 64; ++index) {
        const auto first = h + (Rotate(e, 6) ^ Rotate(e, 11) ^ Rotate(e, 25)) +
                           ((e & f) ^ ((~e) & g)) + constants[index] + words[index];
        const auto second =
            (Rotate(a, 2) ^ Rotate(a, 13) ^ Rotate(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g;
        g = f;
        f = e;
        e = d + first;
        d = c;
        c = b;
        b = a;
        a = first + second;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}
} // namespace

ContentKey ComputeSha256(ByteView bytes) noexcept {
    if ((!bytes.data && bytes.size != 0) || bytes.size > UINT64_MAX / 8) {
        return {};
    }
    std::uint32_t state[8] = {0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
                              0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U};
    std::size_t offset = 0;
    while (bytes.size - offset >= 64) {
        ShaBlock(bytes.data + offset, state);
        offset += 64;
    }
    std::uint8_t tail[128]{};
    const auto remaining = bytes.size - offset;
    if (remaining) {
        std::memcpy(tail, bytes.data + offset, remaining);
    }
    tail[remaining] = 0x80;
    const std::size_t tailSize = remaining < 56 ? 64 : 128;
    const auto bits = std::uint64_t(bytes.size) * 8;
    for (unsigned index = 0; index < 8; ++index) {
        tail[tailSize - 1 - index] = static_cast<std::uint8_t>(bits >> (index * 8));
    }
    ShaBlock(tail, state);
    if (tailSize == 128) {
        ShaBlock(tail + 64, state);
    }
    ContentKey result;
    for (unsigned index = 0; index < 8; ++index) {
        for (unsigned byte = 0; byte < 4; ++byte) {
            result.bytes[index * 4 + byte] =
                static_cast<std::uint8_t>(state[index] >> (24 - byte * 8));
        }
    }
    return result;
}
namespace {
bool IsPowerOfTwo(std::uint32_t value) noexcept {
    return value != 0 && (value & (value - 1u)) == 0;
}
std::uint32_t MaxMipLevels(std::uint32_t size) noexcept {
    std::uint32_t levels = 1;
    while (size > 1u) {
        size >>= 1u;
        ++levels;
    }
    return levels;
}
bool ParseEnvironment(const CookedPayloadView& view, CookedEnvironmentDesc* out) noexcept {
    if (view.chunkCount != 4 || view.descriptor.kind != AssetKind::Environment) {
        return false;
    }
    const auto& info = view.chunks[0];
    const auto& sh3 = view.chunks[1];
    const auto& ibl = view.chunks[2];
    const auto& sky = view.chunks[3];
    if (info.tag != kChunkTagEnvInfo || info.length != kCookedEnvInfoByteSize || info.count != 1 ||
        info.stride != kCookedEnvInfoByteSize || info.auxiliary != 0 ||
        sh3.tag != kChunkTagEnvSh3 || sh3.length != kCookedEnvSh3ByteSize ||
        sh3.count != kCookedEnvSh3Count || sh3.stride != 12 || sh3.auxiliary != 0 ||
        ibl.tag != kChunkTagEnvIblMips || sky.tag != kChunkTagEnvSkybox) {
        return false;
    }
    const auto* infoBytes = view.bytes.data + info.offset;
    const std::uint32_t format = Read32(infoBytes);
    const std::uint32_t iblSize = Read32(infoBytes + 4);
    const std::uint32_t iblMipCount = Read32(infoBytes + 8);
    const std::uint32_t skyboxSize = Read32(infoBytes + 12);
    const float defaultIntensityLux = ReadFloat(infoBytes + 16);
    const std::uint32_t flags = Read32(infoBytes + 20);
    if (format != kCookedEnvFormatR11G11B10F || !IsPowerOfTwo(iblSize) || iblSize < 16u ||
        iblSize > 1024u || iblMipCount == 0 || iblMipCount > MaxMipLevels(iblSize) ||
        !IsPowerOfTwo(skyboxSize) || skyboxSize < 16u || skyboxSize > 4096u ||
        !std::isfinite(defaultIntensityLux) || defaultIntensityLux < 0.0f || flags != 0) {
        return false;
    }
    std::array<std::array<float, 3>, kCookedEnvSh3Count> shCoeffs{};
    const auto* shBytes = view.bytes.data + sh3.offset;
    for (std::size_t i = 0; i < kCookedEnvSh3Count; ++i) {
        for (std::size_t c = 0; c < 3; ++c) {
            const float v = ReadFloat(shBytes + (i * 3 + c) * 4);
            if (!std::isfinite(v)) {
                return false;
            }
            shCoeffs[i][c] = v;
        }
    }
    std::uint64_t expectedIblBytes = 0;
    for (std::uint32_t mip = 0; mip < iblMipCount; ++mip) {
        const std::uint64_t dim = std::max<std::uint32_t>(1u, iblSize >> mip);
        expectedIblBytes += 6ULL * dim * dim * 4ULL;
    }
    const std::uint64_t expectedSkyboxBytes =
        6ULL * std::uint64_t(skyboxSize) * std::uint64_t(skyboxSize) * 4ULL;
    if (ibl.length != expectedIblBytes || ibl.count != iblMipCount * 6u || ibl.stride != 4u ||
        ibl.auxiliary != iblSize || sky.length != expectedSkyboxBytes || sky.count != 6u ||
        sky.stride != 4u || sky.auxiliary != skyboxSize) {
        return false;
    }
    if (out) {
        out->format = format;
        out->iblSize = iblSize;
        out->iblMipCount = iblMipCount;
        out->skyboxSize = skyboxSize;
        out->defaultIntensityLux = defaultIntensityLux;
        out->flags = flags;
        out->sh3Irradiance = shCoeffs;
        out->iblMips = {view.bytes.data + ibl.offset, static_cast<std::size_t>(ibl.length)};
        out->skybox = {view.bytes.data + sky.offset, static_cast<std::size_t>(sky.length)};
    }
    return true;
}
Core::RuntimeResult ValidateMeshPayload(const CookedPayloadView& candidate,
                                        const CookedValidationLimits& limits) {
    return Mesh(candidate, limits) ? Core::RuntimeResult::Success() : Invalid("Asset.Cooked.Mesh");
}
Core::RuntimeResult ValidateTexturePayload(const CookedPayloadView& candidate,
                                           const CookedValidationLimits& limits) {
    return Texture(candidate, limits) ? Core::RuntimeResult::Success()
                                      : Invalid("Asset.Cooked.Texture");
}
Core::RuntimeResult ValidateMaterialPayload(const CookedPayloadView& candidate,
                                            const CookedValidationLimits&) {
    return Material(candidate) ? Core::RuntimeResult::Success() : Invalid("Asset.Cooked.Material");
}
Core::RuntimeResult ValidateDocumentPayload(const CookedPayloadView& candidate,
                                            const CookedValidationLimits&) {
    return Document(candidate) ? Core::RuntimeResult::Success() : Invalid("Asset.Cooked.Document");
}
Core::RuntimeResult ValidateEnvironmentPayload(const CookedPayloadView& candidate,
                                               const CookedValidationLimits&) {
    return ParseEnvironment(candidate, nullptr) ? Core::RuntimeResult::Success()
                                                : Invalid("Asset.Cooked.Environment");
}
} // namespace

void RegisterBuiltInAssetPayloadValidators(AssetPayloadRegistry& registry) noexcept {
    (void)registry.Register(kAssetTypeMesh, &ValidateMeshPayload);
    (void)registry.Register(kAssetTypeTexture, &ValidateTexturePayload);
    (void)registry.Register(kAssetTypeMaterial, &ValidateMaterialPayload);
    (void)registry.Register(kAssetTypeWorldDoc, &ValidateDocumentPayload);
    (void)registry.Register(kAssetTypeLevelDoc, &ValidateDocumentPayload);
    (void)registry.Register(kAssetTypeModelDoc, &ValidateDocumentPayload);
    (void)registry.Register(kAssetTypeEnvironment, &ValidateEnvironmentPayload);

    (void)registry.RegisterTypeTraits(AssetTypeTraits{kAssetTypeMesh, ".jetmesh", false, {kAssetTypeMaterial}, 1});
    (void)registry.RegisterTypeTraits(AssetTypeTraits{kAssetTypeTexture, ".jettex", false, {}, 0});
    (void)registry.RegisterTypeTraits(AssetTypeTraits{kAssetTypeMaterial, ".jetmat", false, {}, 0});
    (void)registry.RegisterTypeTraits(AssetTypeTraits{kAssetTypeWorldDoc, ".jetworld", true, {kAssetTypeLevelDoc}, 1});
    (void)registry.RegisterTypeTraits(AssetTypeTraits{kAssetTypeLevelDoc, ".jetlevel", true, {}, 0});
    (void)registry.RegisterTypeTraits(AssetTypeTraits{kAssetTypeModelDoc, ".jetmodel", true, {kAssetTypeMesh, kAssetTypeMaterial}, 2});
    (void)registry.RegisterTypeTraits(AssetTypeTraits{kAssetTypeEnvironment, ".jetenv", false, {}, 0});
}

Core::RuntimeResult ValidateCookedPayload(ByteView bytes, const CookedPayloadDesc& expected,
                                          const CookedValidationLimits& limits,
                                          const AssetPayloadRegistry& registry,
                                          CookedPayloadView& output) {
    if (bytes.size > limits.maxPayloadBytes) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded,
                                            "Asset.Cooked.Header",
                                            "Payload exceeds the selected admission profile.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    if (!bytes.data || bytes.size < 96 || bytes.size > limits.maxPayloadBytes ||
        bytes.size != expected.byteSize || !expected.id.IsValid() || !expected.key.IsValid() ||
        !expected.digest.IsValid()) {
        return Invalid("Asset.Cooked.Header");
    }
    const AssetTypeId resolvedTypeId = expected.ResolvedTypeId();
    if (!resolvedTypeId.IsValid()) {
        return Invalid("Asset.Cooked.Header");
    }
    AssetKind builtInKind = expected.kind;
    const bool isBuiltIn = FromAssetTypeId(resolvedTypeId, builtInKind);
    if (isBuiltIn && expected.typeId.IsValid() && builtInKind != expected.kind) {
        return Invalid("Asset.Cooked.Header");
    }

    const auto* header = bytes.data;
    const auto wireKind = Read32(header + 84);
    const bool v1 = std::memcmp(header, "JETCOOK1", 8) == 0 && Read32(header + 8) == 1;
    const bool v2 = std::memcmp(header, "JETCOOK2", 8) == 0 && Read32(header + 8) == 2;
    const bool v3 =
        std::memcmp(header, "JETCOOK3", 8) == 0 && Read32(header + 8) == kCookedEnvelopeVersion3;
    const bool wireTypeValid =
        isBuiltIn
            ? ((v1 ? (wireKind >= 1 && wireKind <= 3)
                   : (v2 ? (wireKind >= 4 && wireKind <= 6) : (wireKind == 1 || wireKind == 7))) &&
               wireKind == static_cast<std::uint32_t>(builtInKind))
            : (v3 && wireKind == resolvedTypeId.value);
    if ((!v1 && !v2 && !v3) || Read32(header + 12) != 96 ||
        !std::equal(expected.id.bytes.begin(), expected.id.bytes.end(), header + 16) ||
        !std::equal(expected.key.bytes.begin(), expected.key.bytes.end(), header + 32) ||
        Read64(header + 64) != bytes.size || !wireTypeValid || Read64(header + 88) != 0) {
        return Invalid("Asset.Cooked.Header");
    }
    CookedPayloadView candidate;
    candidate.bytes = bytes;
    candidate.descriptor = expected;
    candidate.descriptor.typeId = resolvedTypeId;
    candidate.chunkCount = Read32(header + 80);
    if (Read64(header + 72) != 96 || candidate.chunkCount == 0 ||
        candidate.chunkCount > candidate.chunks.size() ||
        candidate.chunkCount > (bytes.size - 96) / 32 ||
        (v3 && isBuiltIn &&
         ((wireKind == 1 && candidate.chunkCount != 5) ||
          (wireKind == 7 && candidate.chunkCount != 4)))) {
        return Invalid("Asset.Cooked.Bounds");
    }
    const auto tableEnd = 96 + std::uint64_t(candidate.chunkCount) * 32;
    for (std::uint32_t index = 0; index < candidate.chunkCount; ++index) {
        const auto* encoded = bytes.data + 96 + index * 32;
        auto& chunk = candidate.chunks[index];
        chunk = {Read32(encoded),      Read32(encoded + 4),  Read64(encoded + 8),
                 Read64(encoded + 16), Read32(encoded + 24), Read32(encoded + 28)};
        if (chunk.offset < tableEnd || chunk.offset > bytes.size ||
            (chunk.length == 0 && !(v2 && index == 1) && !(v3 && isBuiltIn && wireKind == 1 && index == 4) &&
             !(v1 && isBuiltIn && wireKind == 3 && index == 1 && chunk.tag == kChunkTagDeps) &&
             !(v3 && !isBuiltIn && chunk.tag == kChunkTagDeps)) ||
            chunk.length > bytes.size - chunk.offset) {
            return Invalid("Asset.Cooked.Bounds");
        }
        for (std::uint32_t previous = 0; previous < index; ++previous) {
            const auto& other = candidate.chunks[previous];
            if (chunk.offset < other.offset + other.length &&
                other.offset < chunk.offset + chunk.length) {
                return Invalid("Asset.Cooked.Bounds");
            }
        }
    }
    if (ComputeSha256(bytes) != expected.digest) {
        return Invalid("Asset.Cooked.Hash");
    }
    const ValidatePayloadFn validator = registry.Find(resolvedTypeId);
    if (!validator) {
        return Invalid("Asset.Cooked.Type");
    }
    auto bodyResult = validator(candidate, limits);
    if (!bodyResult) {
        return bodyResult;
    }
    output = candidate;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ValidateCookedPayload(ByteView bytes, const CookedPayloadDesc& expected,
                                          const CookedValidationLimits& limits,
                                          CookedPayloadView& output) {
    return ValidateCookedPayload(bytes, expected, limits, DefaultAssetPayloadRegistry(), output);
}
Core::RuntimeResult DecodeMeshSections(const CookedPayloadView& payload,
                                       MeshSectionsView& output) noexcept {
    return ParseMeshSections(payload, &output);
}
Core::RuntimeResult DecodeCookedMaterial(const CookedPayloadView& payload,
                                         CookedMaterialDesc& output) noexcept {
    if (!payload.bytes.data || payload.descriptor.kind != AssetKind::Material) {
        return Invalid("Asset.Cooked.Material");
    }
    CookedMaterialDesc decoded{};
    if (!ParseMaterial(payload, &decoded)) {
        return Invalid("Asset.Cooked.Material");
    }
    output = decoded;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult DecodeCookedEnvironment(const CookedPayloadView& payload,
                                            CookedEnvironmentDesc& output) noexcept {
    if (!payload.bytes.data || payload.descriptor.kind != AssetKind::Environment) {
        return Invalid("Asset.Cooked.Environment");
    }
    CookedEnvironmentDesc decoded{};
    if (!ParseEnvironment(payload, &decoded)) {
        return Invalid("Asset.Cooked.Environment");
    }
    output = decoded;
    return Core::RuntimeResult::Success();
}
} // namespace JetEngine::Asset
