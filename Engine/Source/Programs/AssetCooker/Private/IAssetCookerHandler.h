#pragma once

#include "AssetTypeId.h"
#include "ContentCooker.h"
#include "CookedEnvelopeWriter.h"
#include "RuntimeResult.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace JetEngine::AssetCooker {

struct CookContext final {
    const CookContentOptions* options = nullptr;
    std::filesystem::path projectRoot;
    std::set<std::array<std::uint8_t, 16>> seenAssetIds;
    std::vector<CookedAssetRecord> cookedAssets;
    std::map<std::string, std::size_t> cookedTexByPath;
    std::map<std::string, std::size_t> cookedMatByPath;
    std::map<std::uint32_t, CookedMaterialPackageRecord> emittedPackages;
    std::map<std::uint32_t, Bytes> emittedPackageBytes;
    std::map<std::uint32_t, CookedShaderRecord> emittedShaders;
    std::map<std::uint32_t, Asset::ContentKey> variantMaterialKey;

    [[nodiscard]] Core::RuntimeResult EnsureVariantKey(std::uint32_t variantId,
                                                       Asset::ContentKey& outKey);
};

class IAssetCookerHandler {
public:
    virtual ~IAssetCookerHandler() = default;

    [[nodiscard]] virtual const char* SourceExtension() const noexcept = 0;
    [[nodiscard]] virtual Asset::AssetTypeId TypeId() const noexcept = 0;
    [[nodiscard]] virtual std::uint32_t CookOrder() const noexcept = 0;
    [[nodiscard]] virtual Core::RuntimeResult CookFile(const std::string& relPath,
                                                       CookContext& ctx) const = 0;
};

} // namespace JetEngine::AssetCooker
