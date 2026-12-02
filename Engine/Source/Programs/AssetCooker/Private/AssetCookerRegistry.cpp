#include "AssetCookerRegistry.h"

#include <algorithm>
#include <cstring>

namespace JetEngine::AssetCooker {

namespace {
Core::RuntimeResult FailRegistry(Core::RuntimeResultCode code, const char* message) {
    return Core::RuntimeResult::Failure(code, "AssetCooker.Registry", message,
                                        Core::RuntimeResultSeverity::Recoverable);
}
} // namespace

Core::RuntimeResult AssetCookerRegistry::Register(const IAssetCookerHandler* handler) {
    if (!handler || !handler->SourceExtension() || handler->SourceExtension()[0] == '\0' ||
        !handler->TypeId().IsValid()) {
        return FailRegistry(Core::RuntimeResultCode::InvalidArgument,
                            "Handler, source extension, and AssetTypeId must be valid.");
    }
    for (std::size_t i = 0; i < count_; ++i) {
        if (std::strcmp(handlers_[i]->SourceExtension(), handler->SourceExtension()) == 0 ||
            handlers_[i]->TypeId() == handler->TypeId()) {
            return FailRegistry(Core::RuntimeResultCode::InvalidArgument,
                                "Duplicate cooker handler extension or AssetTypeId.");
        }
    }
    if (count_ >= kMaxCookerHandlers) {
        return FailRegistry(Core::RuntimeResultCode::CapacityExceeded,
                            "AssetCookerRegistry capacity exceeded.");
    }
    handlers_[count_++] = handler;
    return Core::RuntimeResult::Success();
}

const IAssetCookerHandler* AssetCookerRegistry::FindByExtension(
    const std::string& ext) const noexcept {
    for (std::size_t i = 0; i < count_; ++i) {
        if (ext == handlers_[i]->SourceExtension()) {
            return handlers_[i];
        }
    }
    return nullptr;
}

const IAssetCookerHandler* AssetCookerRegistry::FindByTypeId(
    Asset::AssetTypeId typeId) const noexcept {
    if (!typeId.IsValid()) {
        return nullptr;
    }
    for (std::size_t i = 0; i < count_; ++i) {
        if (handlers_[i]->TypeId() == typeId) {
            return handlers_[i];
        }
    }
    return nullptr;
}

std::vector<const IAssetCookerHandler*> AssetCookerRegistry::OrderedHandlers() const {
    std::vector<const IAssetCookerHandler*> ordered(handlers_.begin(), handlers_.begin() + count_);
    std::stable_sort(ordered.begin(), ordered.end(),
                     [](const IAssetCookerHandler* a, const IAssetCookerHandler* b) {
                         if (a->CookOrder() != b->CookOrder()) {
                             return a->CookOrder() < b->CookOrder();
                         }
                         return std::strcmp(a->SourceExtension(), b->SourceExtension()) < 0;
                     });
    return ordered;
}

void AssetCookerRegistry::Clear() noexcept {
    handlers_ = {};
    count_ = 0;
}

void RegisterBuiltInCookerHandlers(AssetCookerRegistry& registry) {
    (void)registry.Register(&GetTextureCookerHandler());
    (void)registry.Register(&GetMaterialCookerHandler());
    (void)registry.Register(&GetMeshCookerHandler());
    (void)registry.Register(&GetEnvCookerHandler());
}

const AssetCookerRegistry& DefaultAssetCookerRegistry() {
    static const AssetCookerRegistry registry = []() {
        AssetCookerRegistry instance;
        RegisterBuiltInCookerHandlers(instance);
        return instance;
    }();
    return registry;
}

} // namespace JetEngine::AssetCooker
