#include "AssetSessionValidation.h"
#include "MeshSections.h"
#include <algorithm>
#include <cstring>

namespace JetEngine::Asset {

bool DependencyAllowedForType(AssetTypeId ownerType, AssetTypeId targetType) noexcept {
    return DefaultAssetPayloadRegistry().IsDependencyAllowed(ownerType, targetType);
}

bool CheckDependencyTable(const CookedPayloadView& view, const CookedChunk& deps,
                          const CookedPayloadDesc* sortedEntries, std::size_t count) {
    if (deps.stride != 48 || deps.length != std::uint64_t(deps.count) * 48)
        return false;
    const AssetTypeId ownerType = view.descriptor.ResolvedTypeId();
    for (std::uint32_t i = 0; i < deps.count; ++i) {
        const auto* row = view.bytes.data + deps.offset + std::uint64_t(i) * 48;
        CookedPayloadDesc needle{};
        std::copy_n(row, 16, needle.id.bytes.begin());
        std::copy_n(row + 16, 32, needle.key.bytes.begin());
        bool matched = false;
        for (const auto* it =
                 std::lower_bound(sortedEntries, sortedEntries + count, needle, LessByIdKey);
             it != sortedEntries + count && it->id == needle.id && it->key == needle.key; ++it) {
            if (DependencyAllowedForType(ownerType, it->ResolvedTypeId())) {
                matched = true;
                break;
            }
        }
        if (!matched)
            return false;
    }
    return true;
}

bool DefinitionDependencies(const CookedPayloadView& view, const CookedPayloadDesc* sortedEntries,
                            std::size_t count) {
    const AssetTypeId ownerType = view.descriptor.ResolvedTypeId();
    if (ownerType == kAssetTypeMesh) {
        if (view.chunkCount == 2)
            return true;
        if (view.chunkCount != 5 || view.chunks[4].tag != kChunkTagDeps)
            return false;
        return CheckDependencyTable(view, view.chunks[4], sortedEntries, count);
    }
    if (ownerType == kAssetTypeWorldDoc || ownerType == kAssetTypeLevelDoc ||
        ownerType == kAssetTypeModelDoc) {
        return CheckDependencyTable(view, view.chunks[1], sortedEntries, count);
    }
    if (ownerType == kAssetTypeMaterial) {
        return true;
    }
    // Type-agnostic dependency closure for any other asset carrying a kChunkTagDeps chunk.
    for (std::uint32_t c = 0; c < view.chunkCount; ++c) {
        if (view.chunks[c].tag == kChunkTagDeps) {
            if (!CheckDependencyTable(view, view.chunks[c], sortedEntries, count))
                return false;
        }
    }
    return true;
}

bool MaterialDependencies(const CookedPayloadView& view, const AssetId* sortedTextures,
                          std::size_t textureCount) noexcept {
    if (view.descriptor.kind != AssetKind::Material)
        return true;
    const auto& chunk = view.chunks[0];
    const auto* base = view.bytes.data + chunk.offset;
    if (chunk.length >= 96 && std::memcmp(base, "JMAT", 4) == 0) {
        const std::uint32_t mask =
            static_cast<std::uint32_t>(base[8]) |
            (static_cast<std::uint32_t>(base[9]) << 8) |
            (static_cast<std::uint32_t>(base[10]) << 16) |
            (static_cast<std::uint32_t>(base[11]) << 24);
        for (std::size_t slot = 0; slot < kCookedMaterialTextureSlots; ++slot) {
            if ((mask & (1u << slot)) == 0u)
                continue;
            AssetId texture{};
            std::copy_n(base + 96 + slot * 16, 16, texture.bytes.begin());
            if (!std::binary_search(sortedTextures, sortedTextures + textureCount, texture,
                                    LessByAssetId))
                return false;
        }
        return true;
    }
    if (chunk.length == 48)
        return true;
    AssetId texture;
    std::copy_n(base + 48, 16, texture.bytes.begin());
    return std::binary_search(sortedTextures, sortedTextures + textureCount, texture,
                              LessByAssetId);
}

void AssetSessionService::Prepare(PreparationWork& work) {
    if (!work.data_)
        return;
    auto& data = *work.data_;
    if (data.done->load(std::memory_order_acquire))
        return;
    try {
        if (data.cancelled->load(std::memory_order_acquire))
            data.result = Core::RuntimeResultCode::Cancelled;
        else if (data.isMaterialPackage) {
            data.result =
                (ComputeSha256({data.bytes, static_cast<std::size_t>(data.materialByteSize)}) ==
                 data.materialDigest)
                    ? Core::RuntimeResultCode::Success
                    : Core::RuntimeResultCode::DataInvalid;
        } else {
            const auto validated = ValidateCookedPayload(
                {data.bytes, static_cast<std::size_t>(data.descriptor.byteSize)}, data.descriptor,
                data.limits, data.prepared);
            data.result = validated.Code();
            if (validated &&
                !DefinitionDependencies(data.prepared, data.catalog, data.catalogCount))
                data.result = Core::RuntimeResultCode::DataInvalid;
            if (validated && data.descriptor.kind == AssetKind::Material) {
                if (!MaterialDependencies(data.prepared, data.textures, data.textureCount))
                    data.result = Core::RuntimeResultCode::DataInvalid;
            }
        }
    } catch (...) {
        data.result = Core::RuntimeResultCode::CapacityExceeded;
    }
    data.done->store(true, std::memory_order_release);
}

} // namespace JetEngine::Asset
