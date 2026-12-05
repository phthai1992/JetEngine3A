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

Core::RuntimeResult AssetPayloadRegistry::RegisterTypeTraits(const AssetTypeTraits& traits) {
    if (!traits.typeId.IsValid()) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Asset.PayloadRegistry",
                                            "AssetTypeTraits typeId must be valid.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    for (std::size_t i = 0; i < typeTraitsCount_; ++i) {
        if (typeTraits_[i].typeId == traits.typeId) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "Asset.PayloadRegistry",
                                                "AssetTypeTraits for typeId is already registered.",
                                                Core::RuntimeResultSeverity::Recoverable);
        }
    }
    if (typeTraitsCount_ >= kMaxAssetTypes) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded,
                                            "Asset.PayloadRegistry",
                                            "AssetTypeTraits capacity exceeded.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    typeTraits_[typeTraitsCount_++] = traits;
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

const AssetTypeTraits* AssetPayloadRegistry::FindTypeTraits(AssetTypeId typeId) const noexcept {
    if (!typeId.IsValid()) {
        return nullptr;
    }
    for (std::size_t i = 0; i < typeTraitsCount_; ++i) {
        if (typeTraits_[i].typeId == typeId) {
            return &typeTraits_[i];
        }
    }
    return nullptr;
}

AssetTypeId AssetPayloadRegistry::FindTypeIdByExtension(std::string_view extension) const noexcept {
    if (extension.empty()) {
        return AssetTypeId{};
    }
    for (std::size_t i = 0; i < typeTraitsCount_; ++i) {
        if (typeTraits_[i].sourceExtension && extension == typeTraits_[i].sourceExtension) {
            return typeTraits_[i].typeId;
        }
    }
    for (std::size_t i = 0; i < typeTraitsCount_; ++i) {
        if (typeTraits_[i].sourceExtension) {
            std::string_view ext(typeTraits_[i].sourceExtension);
            if (extension.size() == ext.size()) {
                bool match = true;
                for (std::size_t j = 0; j < extension.size(); ++j) {
                    char a = extension[j];
                    char b = ext[j];
                    if (a >= 'A' && a <= 'Z') a = char(a - 'A' + 'a');
                    if (b >= 'A' && b <= 'Z') b = char(b - 'A' + 'a');
                    if (a != b) {
                        match = false;
                        break;
                    }
                }
                if (match) return typeTraits_[i].typeId;
            }
        }
    }
    return AssetTypeId{};
}

bool AssetPayloadRegistry::IsDependencyAllowed(AssetTypeId ownerType, AssetTypeId dependencyType) const noexcept {
    if (!ownerType.IsValid() || !dependencyType.IsValid()) {
        return false;
    }
    if (ownerType == kAssetTypeLevelDoc) {
        return dependencyType != kAssetTypeWorldDoc;
    }
    const auto* traits = FindTypeTraits(ownerType);
    if (!traits) {
        return true;
    }
    if (traits->allowedDependencyCount == 0) {
        return false;
    }
    for (std::uint32_t i = 0; i < traits->allowedDependencyCount; ++i) {
        if (traits->allowedDependencies[i] == dependencyType) {
            return true;
        }
    }
    return false;
}

bool AssetPayloadRegistry::Contains(AssetTypeId typeId) const noexcept {
    return Find(typeId) != nullptr;
}

void AssetPayloadRegistry::Clear() noexcept {
    entries_ = {};
    count_ = 0;
    typeTraits_ = {};
    typeTraitsCount_ = 0;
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
