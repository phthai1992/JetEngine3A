#pragma once
// @je-contract: Docs/Architecture/Contracts/assets-and-resources.md | @je-adr: 0016, 0037
#include "AssetPayloadRegistry.h"
#include "AssetSessionService.h"
#include "CookedPayload.h"
#include "PayloadPages.h"
#include <atomic>
#include <cstdint>

namespace JetEngine::Asset {

inline Core::RuntimeResult Fail(Core::RuntimeResultCode code) {
    return Core::RuntimeResult::Failure(code, "Asset.Session", "Asset operation rejected.",
                                         Core::RuntimeResultSeverity::Recoverable);
}

inline std::uint64_t Domain() noexcept {
    static std::atomic<std::uint64_t> next{1};
    auto value = next.load();
    for (;;) {
        if (!value || value == UINT64_MAX)
            return 0;
        if (next.compare_exchange_weak(value, value + 1))
            return value;
    }
}

inline std::size_t AlignUp(std::size_t value, std::size_t align) noexcept {
    return (value + (align - 1)) & ~(align - 1);
}

inline bool Same(AssetScope a, AssetScope b) noexcept {
    return a.domain == b.domain && a.index == b.index && a.generation == b.generation;
}

inline bool LessByIdKey(const CookedPayloadDesc& a, const CookedPayloadDesc& b) noexcept {
    if (a.id.bytes != b.id.bytes)
        return a.id.bytes < b.id.bytes;
    return a.key.bytes < b.key.bytes;
}

inline bool LessByAssetId(const AssetId& a, const AssetId& b) noexcept {
    return a.bytes < b.bytes;
}

bool DependencyAllowedForType(AssetTypeId ownerType, AssetTypeId targetType) noexcept;
bool CheckDependencyTable(const CookedPayloadView& view, const CookedChunk& deps,
                          const CookedPayloadDesc* sortedEntries, std::size_t count);
bool DefinitionDependencies(const CookedPayloadView& view, const CookedPayloadDesc* sortedEntries,
                            std::size_t count);
bool MaterialDependencies(const CookedPayloadView& view, const AssetId* sortedTextures,
                          std::size_t textureCount) noexcept;

struct AssetSessionService::PreparationWork::Data final {
    Private::PayloadPages allocation;
    CookedPayloadDesc descriptor{};
    CookedValidationLimits limits{};
    CookedPayloadView prepared{};
    CookedPayloadDesc* catalog = nullptr;
    std::uint32_t catalogCount = 0;
    AssetId* textures = nullptr;
    std::uint32_t textureCount = 0, index = 0;
    std::uint64_t domain = 0, session = 0, token = 0, charge = 0;
    bool isMaterialPackage = false;
    std::uint64_t materialByteSize = 0;
    ContentKey materialDigest{};
    std::uint8_t* bytes = nullptr;
    std::atomic<bool>* cancelled = nullptr;
    std::atomic<bool>* done = nullptr;
    Core::RuntimeResultCode result = Core::RuntimeResultCode::Success;
};

} // namespace JetEngine::Asset
