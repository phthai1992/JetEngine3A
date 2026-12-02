#include "TestFramework.h"

#include "EngineRuntime.h"
#include "NullRenderBackend.h"
#include "SandboxGameInstance.h"
#include "World.h"

#include <cstddef>
#include <cstdint>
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

namespace {

using namespace JetEngine;

EngineRuntime::GameInstancePtr NoopGameFactory() {
    return nullptr;
}

JET_TEST("SandboxGameInstance's World identity survives population and closing") {
    // EngineRuntime requires a graphics device to construct even though the
    // game contract no longer sees one; the shared engine test stand-in fills
    // the seat so the project's own sources stay free of graphics contracts
    // (SC-004). Never Initialize()'d.
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime engineForContext(MakeTestRuntimeConfig(graphics, &NoopGameFactory, 0));
    Sandbox::SandboxGameInstance sandbox;
    World::World world(World::WorldId{1}, 1);

    JET_CHECK(sandbox.OnInit(EngineRuntime::GameInstanceContext{9, engineForContext}));
    JET_CHECK(!sandbox.IsWorldPlaying());
    JET_CHECK(sandbox.CurrentWorldId().Value() == 0);

    const auto desc = sandbox.StartupWorld();
    JET_CHECK(desc.IsUsable());
    JET_CHECK(sandbox.OnWorldOpening(world, desc, {}));
    const World::WorldId worldId = sandbox.CurrentWorldId();
    JET_CHECK(worldId.Value() != 0);
    JET_CHECK(sandbox.IsWorldPlaying());

    (void)sandbox.OnWorldClosing(world, {}, EngineRuntime::WorldCloseReason::SessionEnded);
    JET_CHECK(!sandbox.IsWorldPlaying());
    JET_CHECK(sandbox.CurrentWorldId().Value() == 0);

    (void)sandbox.OnShutdown();
    JET_CHECK(!sandbox.IsWorldPlaying());
}

} // namespace
