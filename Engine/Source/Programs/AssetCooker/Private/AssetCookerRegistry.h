#pragma once

#include "AssetTypeId.h"
#include "IAssetCookerHandler.h"
#include "RuntimeResult.h"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace JetEngine::AssetCooker {

inline constexpr std::size_t kMaxCookerHandlers = 32;

class AssetCookerRegistry final {
public:
    AssetCookerRegistry() noexcept = default;

    [[nodiscard]] Core::RuntimeResult Register(const IAssetCookerHandler* handler);
    [[nodiscard]] const IAssetCookerHandler* FindByExtension(const std::string& ext) const noexcept;
    [[nodiscard]] const IAssetCookerHandler* FindByTypeId(Asset::AssetTypeId typeId) const noexcept;
    [[nodiscard]] std::vector<const IAssetCookerHandler*> OrderedHandlers() const;
    [[nodiscard]] std::size_t Count() const noexcept { return count_; }
    void Clear() noexcept;

private:
    std::array<const IAssetCookerHandler*, kMaxCookerHandlers> handlers_{};
    std::size_t count_ = 0;
};

[[nodiscard]] const IAssetCookerHandler& GetTextureCookerHandler() noexcept;
[[nodiscard]] const IAssetCookerHandler& GetMaterialCookerHandler() noexcept;
[[nodiscard]] const IAssetCookerHandler& GetMeshCookerHandler() noexcept;
[[nodiscard]] const IAssetCookerHandler& GetEnvCookerHandler() noexcept;

void RegisterBuiltInCookerHandlers(AssetCookerRegistry& registry);
[[nodiscard]] const AssetCookerRegistry& DefaultAssetCookerRegistry();

} // namespace JetEngine::AssetCooker
