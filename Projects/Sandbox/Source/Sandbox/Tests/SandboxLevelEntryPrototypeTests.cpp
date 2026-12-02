#include "../Private/SandboxLevelEntryPrototype.h"
#include "LevelEntryFixture.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "RenderSceneBuilder.h"
#include <cstring>
#include <cstdio>
#include <cmath>
#include <type_traits>
namespace {
template <typename GameArg>
JetEngine::EngineRuntime::EngineRuntimeConfig MakeTestRuntimeConfig(
    JetEngine::RenderBackend::IRenderBackend& backend, GameArg&& game,
    JetEngine::EngineRuntime::RuntimeSessionGeneration generation,
    JetEngine::EngineRuntime::RuntimeFailureInjection failureInjection = JetEngine::EngineRuntime::RuntimeFailureInjection{},
    JetEngine::Asset::IAssetByteSource* bytes = nullptr,
    const JetEngine::Asset::ProjectContentDesc* content = nullptr,
    JetEngine::Asset::ProjectContentLimits contentLimits = {},
    JetEngine::EngineRuntime::IGameDiagnosticSink* observer = nullptr,
    std::uint32_t preparationWorkers = 0) {
    JetEngine::EngineRuntime::EngineRuntimeConfig cfg{};
    cfg.renderBackend = &backend;
    if constexpr (std::is_base_of_v<JetEngine::EngineRuntime::IGameInstanceSource,
                                    std::remove_cv_t<std::remove_reference_t<GameArg>>>) {
        cfg.gameSource = &game;
    } else {
        cfg.gameFactory = game;
    }
    cfg.sessionGeneration = generation;
    cfg.failureInjection = failureInjection;
    cfg.assetBytes = bytes;
    cfg.startupContent = content;
    cfg.contentLimits = contentLimits;
    cfg.diagnosticObserver = observer;
    cfg.preparationWorkers = preparationWorkers;
    return cfg;
}
} // namespace
namespace JetEngine::Sandbox {
namespace {
namespace R = EngineRuntime;
JET_TEST(
    "Sandbox real v1 Level entry opens streams selectively closes and replaces without World wrappers") {
    Tests::FixtureLevelEntryRecords records("Sandbox");
    SandboxEntryWitness witness;
    Core::Owned<R::IGameInstanceSource> source;
    R::SourceBootOptions boot;
    boot.rootKind = R::ContentRootKind::LevelDocument;
    boot.level = records.first;
    boot.policy = R::WorldStartupPolicy::Deferred;
    boot.catalog = &records.catalog;
    JET_CHECK(CreateSandboxLevelEntryPrototype(boot, witness, source));
    Tests::CookedFixtureSource bytes;
    Tests::NullRenderBackend graphics;
    R::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 21321, R::RuntimeFailureInjection{}, &bytes,
                             &records.catalog));
    JET_CHECK(runtime.Initialize({}));
    for (unsigned n = 0; n < 256 && runtime.GetStartupStatus().state == R::StartupState::Preparing;
         ++n)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.GetStartupStatus().state == R::StartupState::Ready && runtime.CurrentWorld());
    auto world = runtime.CurrentWorld()->Id();
    auto main = witness.main;
    auto mainView = witness.mainView;
    JET_CHECK(main.IsValid() && runtime.Objects().Resolve(main.Object()) && witness.speed == .75 &&
              witness.configured == 1);
    JET_CHECK(
        std::strcmp(runtime.Objects().Resolve(main.Object())->GetClass().name, "SavedMover") == 0);
    unsigned slot = 0;
    for (unsigned n = 1; n < witness.set.count; ++n)
        if (witness.set.levels[n].asset == records.second)
            slot = n;
    JET_CHECK(slot && !witness.set.levels[slot].required);
    R::LevelRequestReceipt loaded;
    JET_CHECK(runtime.RequestLevel(slot, R::LevelTarget::Active, loaded));
    R::LevelOperationStatus status;
    for (unsigned n = 0; n < 256; ++n) {
        JET_CHECK(runtime.Tick(.02, {}));
        JET_CHECK(runtime.LevelStatus(loaded.operation, status));
        if (status.state == R::ContentOperationState::Succeeded)
            break;
    }
    JET_CHECK(status.actual == R::LevelActualState::Active &&
              runtime.CurrentWorld()->Id() == world && witness.speed == -.5);
    auto streamed = witness.stream;
    JET_CHECK(streamed.IsValid() && streamed.Object() != main.Object());
    RenderCore::RenderScene scene;
    RenderCore::RenderSceneBuilder builder(scene);
    builder.Begin();
    runtime.CurrentWorld()->ExtractRenderScene(builder);
    JET_CHECK(scene.items.size() == 2);
    bool moved = false;
    for (const auto& item : scene.items)
        if (std::abs(float(item.world.Elem(3, 2)) + 3.f) < .001f &&
            float(item.world.Elem(3, 0)) > 0)
            moved = true;
    JET_CHECK(moved);
    R::LevelRequestReceipt unloaded;
    JET_CHECK(runtime.RequestLevel(slot, R::LevelTarget::Unloaded, unloaded));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld()->Id() == world && runtime.Objects().Resolve(main.Object()) &&
              !runtime.Objects().Resolve(streamed.Object()));
    R::LevelRequestReceipt opened;
    JET_CHECK(runtime.RequestOpenLevel(records.second, opened));
    for (unsigned n = 0; n < 256; ++n) {
        JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(runtime.LevelStatus(opened.operation, status));
        if (status.state == R::ContentOperationState::Succeeded)
            break;
    }
    JET_CHECK(status.state == R::ContentOperationState::Succeeded &&
              runtime.CurrentWorld()->Id() != world && !runtime.Objects().Resolve(main.Object()) &&
              !mainView.IsOpen());
    JET_CHECK(runtime.LevelStatus(unloaded.operation, status) &&
              status.state == R::ContentOperationState::Succeeded &&
              status.kind == R::ContentOperationKind::UnloadStreamLevel &&
              status.asset == records.second);
    auto replacement = runtime.CurrentWorld()->Id();
    JET_CHECK(witness.main.Object().domain == main.Object().domain && witness.configured == 1);
    JET_CHECK(runtime.RequestOpenLevel(records.second, opened));
    for (unsigned n = 0; n < 256 && runtime.CurrentWorld()->Id() == replacement; ++n)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld()->Id() != replacement &&
              runtime.ContentResources().memory.planCurrent == 0);
    std::printf(
        "Sandbox entry identities: initialWorld=%llu replacementWorld=%llu restartedWorld=%llu survivor=%llu:%u:%u removed=%llu:%u:%u\n",
        (unsigned long long)world.Value(), (unsigned long long)replacement.Value(),
        (unsigned long long)runtime.CurrentWorld()->Id().Value(),
        (unsigned long long)main.Object().domain, main.Object().index, main.Object().generation,
        (unsigned long long)streamed.Object().domain, streamed.Object().index,
        streamed.Object().generation);
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(runtime.Objects().AliveCount() == 0);
    std::printf(
        "Sandbox entry proof: kind4=0 speedA=0.75 speedB=-0.5 fresh_world=1 survivors=1 session_configures=%u authored_constructs=%u\n",
        witness.configured, witness.constructed);
}
}
}
