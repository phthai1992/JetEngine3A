#include "AssetPayloadRegistry.h"

namespace JetEngine::Asset {

Core::RuntimeResult AssetPayloadRegistry::Register(AssetTypeId typeId,
                                                   ValidatePayloadFn validator) {
    if (!typeId.IsValid() || !validator) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Asset.PayloadRegistry",
                                            "AssetTypeId and validator must be valid.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    for (std::size_t i = 0; i < count_; ++i) {
        if (entries_[i].typeId == typeId) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "Asset.PayloadRegistry",
                                                "AssetTypeId is already registered.",
                                                Core::RuntimeResultSeverity::Recoverable);
        }
    }
    if (count_ >= kMaxAssetTypes) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded,
                                            "Asset.PayloadRegistry",
                                            "AssetPayloadRegistry capacity exceeded.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    entries_[count_++] = Entry{typeId, validator};
    return Core::RuntimeResult::Success();
}

ValidatePayloadFn AssetPayloadRegistry::Find(AssetTypeId typeId) const noexcept {
    if (!typeId.IsValid()) {
        return nullptr;
    }
    for (std::size_t i = 0; i < count_; ++i) {
        if (entries_[i].typeId == typeId) {
            return entries_[i].validator;
        }
    }
    return nullptr;
}

bool AssetPayloadRegistry::Contains(AssetTypeId typeId) const noexcept {
    return Find(typeId) != nullptr;
}

void AssetPayloadRegistry::Clear() noexcept {
    entries_ = {};
    count_ = 0;
}

AssetPayloadRegistry& DefaultAssetPayloadRegistry() noexcept {
    static AssetPayloadRegistry registry = []() {
        AssetPayloadRegistry instance;
        RegisterBuiltInAssetPayloadValidators(instance);
        return instance;
    }();
    return registry;
}

} // namespace JetEngine::Asset
