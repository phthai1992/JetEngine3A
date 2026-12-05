#pragma once
// @je-contract: Docs/Architecture/Contracts/assets-and-resources.md | @je-adr: 0016, 0037
#include "AssetTypeId.h"
#include "CookedPayload.h"
#include <array>
#include <cstddef>

namespace JetEngine::Asset {

inline constexpr std::size_t kMaxAssetTypes = 32;

using ValidatePayloadFn = Core::RuntimeResult (*)(const CookedPayloadView& candidate,
                                                  const CookedValidationLimits& limits);

class AssetPayloadRegistry final {
public:
    AssetPayloadRegistry() noexcept = default;

    [[nodiscard]] Core::RuntimeResult Register(AssetTypeId typeId, ValidatePayloadFn validator);
    [[nodiscard]] ValidatePayloadFn Find(AssetTypeId typeId) const noexcept;
    [[nodiscard]] bool Contains(AssetTypeId typeId) const noexcept;
    [[nodiscard]] std::size_t Count() const noexcept { return count_; }
    void Clear() noexcept;

private:
    struct Entry final {
        AssetTypeId typeId{};
        ValidatePayloadFn validator = nullptr;
    };

    std::array<Entry, kMaxAssetTypes> entries_{};
    std::size_t count_ = 0;
};

void RegisterBuiltInAssetPayloadValidators(AssetPayloadRegistry& registry) noexcept;
[[nodiscard]] AssetPayloadRegistry& DefaultAssetPayloadRegistry() noexcept;

[[nodiscard]] Core::RuntimeResult ValidateCookedPayload(ByteView bytes,
                                                        const CookedPayloadDesc& expected,
                                                        const CookedValidationLimits& limits,
                                                        const AssetPayloadRegistry& registry,
                                                        CookedPayloadView& output);

} // namespace JetEngine::Asset
