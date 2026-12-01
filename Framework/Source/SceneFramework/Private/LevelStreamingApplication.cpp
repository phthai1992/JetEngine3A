#include "Host/LevelStreamingApplication.h"
#include "LevelContentSession.h"
namespace JetEngine::SceneFramework {
namespace {
class Factory final : public GameFramework::IPlayLevelContentFactory {
public:
    Factory(const Asset::ProjectContentDesc& c, GameFramework::PlayLimits l)
        : catalog(c), limits(l) {
    }
    std::size_t MetadataBytes() const noexcept override {
        return sizeof(*this) + sizeof(Detail::LevelContentSession) +
               4 * sizeof(Detail::PreparedLevel) + 4 * alignof(std::max_align_t);
    }
    Core::RuntimeResult
    CreateSession(GameFramework::PlayPlanStorage storage,
                  Core::Owned<GameFramework::IPlayLevelContentSession>& out) override {
        auto next =
            std::make_unique<Detail::LevelContentSession>(storage, catalog, registry, limits);
        out = std::move(next);
        return Core::RuntimeResult::Success();
    }
    const Asset::ProjectContentDesc& catalog;
    WorldTypeRegistry registry;
    GameFramework::PlayLimits limits;
};
}
Core::RuntimeResult CreateLevelStreamingApplication(
    GameFramework::PlayGameFactory game, const GameFramework::PlayLimits& limits,
    const Asset::ProjectContentDesc& catalog, EngineRuntime::SourceBootOptions boot,
    const WorldTypeCodec* codecs, std::size_t count,
    Core::Owned<EngineRuntime::IGameInstanceSource>& out) {
    return CreateLevelStreamingApplication(game, limits, catalog, boot, codecs, count, nullptr, 0,
                                           out);
}
Core::RuntimeResult CreateLevelStreamingApplication(
    GameFramework::PlayGameFactory game, const GameFramework::PlayLimits& limits,
    const Asset::ProjectContentDesc& catalog, EngineRuntime::SourceBootOptions boot,
    const WorldTypeCodec* codecs, std::size_t count, const ComponentTypeCodec* components,
    std::size_t componentCount, Core::Owned<EngineRuntime::IGameInstanceSource>& out) {
    if (!catalog.ValidCatalog() || count > 127 || componentCount > 128 || (count && !codecs) ||
        (componentCount && !components) ||
        boot.policy != EngineRuntime::WorldStartupPolicy::Deferred)
        return DocumentError("Streaming source catalog/codec/boot options",
                             Core::RuntimeResultCode::InvalidArgument);
    try {
        auto factory = std::make_unique<Factory>(catalog, limits);
        auto r = factory->registry.RegisterSceneObject();
        if (r)
            r = factory->registry.RegisterBuiltinComponents();
        if (!r)
            return r;
        for (std::size_t i = 0; i < count; ++i) {
            r = factory->registry.Register(codecs[i]);
            if (!r)
                return r;
        }
        for (std::size_t i = 0; i < componentCount; ++i) {
            r = factory->registry.RegisterComponent(components[i]);
            if (!r)
                return r;
        }
        return GameFramework::CreatePlayApplication(game, limits, std::move(factory), boot, out);
    } catch (const std::bad_alloc&) {
        return DocumentError("Streaming source metadata",
                             Core::RuntimeResultCode::CapacityExceeded);
    }
}
}
