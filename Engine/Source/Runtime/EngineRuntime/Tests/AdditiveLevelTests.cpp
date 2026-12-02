#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "DrawableStorage.h"
#include "NullRenderBackend.h"
#include "TestFramework.h"
#include "RenderSceneBuilder.h"
#include <cstring>
using namespace JetEngine;
namespace {
struct AdditiveProbe {
    int ready = 0, opens = 0, prepare = 0;
    World::EntityId common{}, room{};
};
AdditiveProbe* additiveProbe = nullptr;
class AdditiveGame final : public EngineRuntime::IGameInstance,
                           public EngineRuntime::ILevelPreparationHost,
                           public EngineRuntime::IAdditiveLevelHost {
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override {
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc d;
        d.name = "Additive";
        return d;
    }
    EngineRuntime::ILevelPreparationHost* QueryLevelPreparationHost() noexcept override {
        return this;
    }
    EngineRuntime::IAdditiveLevelHost* QueryAdditiveLevelHost() noexcept override {
        return this;
    }
    EngineRuntime::InitialLevelSet InitialLevels() const noexcept override {
        EngineRuntime::InitialLevelSet s;
        s.count = 3;
        for (unsigned i = 0; i < 3; ++i) {
            s.levels[i].required = i < 2;
            s.levels[i].asset.bytes[0] = std::uint8_t(i + 1);
        }
        return s;
    }
    Core::RuntimeResult OnWorldOpening(World::World& w, const World::WorldDesc&,
                                       Asset::AssetAccess) override {
        additiveProbe->common = w.CreateEntity();
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnInitialLevelOpening(World::World&, World::LevelId,
                                              std::uint32_t) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnWorldReady(World::World&) override {
        ++additiveProbe->ready;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult AdvanceLevelPreparation(const EngineRuntime::LevelPreparationRequest&,
                                                Asset::AssetAccess,
                                                EngineRuntime::LevelOperationStatus& out) override {
        out.actual = ++additiveProbe->prepare < 3 ? EngineRuntime::LevelActualState::Loading
                                                  : EngineRuntime::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnAdditiveLevelOpening(World::World& w, World::LevelId id,
                                               std::uint32_t) override {
        ++additiveProbe->opens;
        JET_CHECK(w.Phase() == World::WorldPhase::Playing);
        JET_CHECK(!w.IsLevelPublished(id));
        additiveProbe->room = w.CreateEntity(id);
        RenderCore::RenderContent content;
        content.mesh.bytes[0] = 1;
        content.material.bytes[0] = 2;
        JET_CHECK(w.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetRenderContent(additiveProbe->room, content));
        JET_CHECK(w.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(additiveProbe->room, true));
        RenderCore::RenderScene scene;
        RenderCore::RenderSceneBuilder builder(scene);
        builder.Begin();
        w.ExtractRenderScene(builder);
        JET_CHECK(scene.items.empty());
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnLevelClosingChecked(World::World&, World::LevelId,
                                                           bool) override {
        return {};
    }
};
EngineRuntime::GameInstancePtr AdditiveFactory() {
    return std::make_unique<AdditiveGame>();
}
}
JET_TEST(
    "Additive native preparation keeps World time identity and publication until a complete Level commits") {
    AdditiveProbe p;
    additiveProbe = &p;
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntimeConfig config{};
    config.renderBackend = &graphics;
    config.gameFactory = AdditiveFactory;
    config.sessionGeneration = 19000;
    EngineRuntime::EngineRuntime runtime(std::move(config));
    JET_CHECK(runtime.Initialize({}));
    auto* world = runtime.CurrentWorld();
    JET_CHECK(world);
    auto id = world->Id();
    auto gen = world->Generation();
    EngineRuntime::LevelRequestReceipt receipt, again;
    auto requested = runtime.RequestLevel(2, EngineRuntime::LevelTarget::Active, receipt);
    if (!requested)
        throw std::runtime_error(requested.Stage() + ": " + requested.Message());
    JET_CHECK(runtime.RequestLevel(2, EngineRuntime::LevelTarget::Active, again));
    JET_CHECK(again.disposition == EngineRuntime::LevelRequestDisposition::Coalesced);
    JET_CHECK(runtime.Tick(.1, {}));
    JET_CHECK(!p.room.IsValid());
    JET_CHECK(runtime.Tick(.1, {}));
    JET_CHECK(!p.room.IsValid());
    JET_CHECK(runtime.Tick(.1, {}));
    JET_CHECK(runtime.CurrentWorld() == world && world->Id() == id && world->Generation() == gen);
    JET_CHECK(world->TimeSeconds() > .29 && p.ready == 1 && p.opens == 1 &&
              world->IsAlive(p.common));
    EngineRuntime::LevelOperationStatus status;
    JET_CHECK(runtime.LevelStatus(receipt.operation, status));
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Active);
    JET_CHECK(!runtime.RequestLevel(0, EngineRuntime::LevelTarget::Unloaded, again));
    JET_CHECK(world->IsAlive(p.common));
    JET_CHECK(runtime.RequestLevel(2, EngineRuntime::LevelTarget::Unloaded, receipt));
    JET_CHECK(runtime.Tick(.1, {}));
    JET_CHECK(!world->IsAlive(p.room) && world->IsAlive(p.common));
    JET_CHECK(runtime.LevelStatus(receipt.operation, status));
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Unloaded);
    auto oldCommon = p.common;
    World::WorldDesc destination;
    destination.name = "Replacement";
    JET_CHECK(runtime.RequestOpenWorld(destination));
    JET_CHECK(runtime.Tick(.1, {}));
    JET_CHECK(runtime.CurrentWorld()->Id() != id && !runtime.CurrentWorld()->IsAlive(oldCommon) &&
              p.ready == 2);
    JET_CHECK(runtime.FinalizeShutdown());
}
