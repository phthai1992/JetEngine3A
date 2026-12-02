#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "ClassRegistry.h"
#include "EngineRuntime.h"
#include "InputSnapshot.h"
#include "NullRenderBackend.h"
#include "ObjectTable.h"
#include "SandboxGameInstance.h"
#include "World.h"

#include <cstddef>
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
EngineRuntime::GameInstancePtr CreateSandbox() {
    return Sandbox::CreateSandboxGameInstance();
}

} // namespace

// The consumer ADR-0011 requires: a project that names a type, gets an
// instance, uses it, releases it, and leaves the table reporting nothing alive.
// Without it this feature would ship a tier with nothing above it, which the
// ADR names as the thing not to do.

JET_TEST("The project-owned object is released by the runtime close sequencer") {
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime engine(MakeTestRuntimeConfig(graphics, &CreateSandbox, 9));
    JET_CHECK(engine.Initialize(Application::ApplicationLaunchDesc{}));
    auto objects = engine.Objects();
    JET_CHECK(objects.AliveCount() == 1);
    JET_CHECK(engine.Classes().Count() == 1);
    JET_CHECK(engine.BeginShutdown());
    JET_CHECK(objects.AliveCount() == 0);
    JET_CHECK(objects.PendingDestroyCount() == 0);
    JET_CHECK(engine.FinalizeShutdown());
}
JET_TEST("An unregistered type name is a reported rejection, not a crash or a half-built "
         "object (SC-004)") {
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime engine(MakeTestRuntimeConfig(graphics, &NoopGameFactory, 0));
    Sandbox::SandboxGameInstance sandbox;
    JET_CHECK(sandbox.OnInit(EngineRuntime::GameInstanceContext{9, engine}));

    // A misspelling of the project's own type name, which is the realistic
    // failure once the name comes from a file rather than from code.
    for (const char* wrong : {"SandboxConfiguredObjects", "sandboxconfiguredobject", "Missing"}) {
        const ObjectRuntime::ObjectId rejected =
            engine.Objects().CreateByName(engine.Classes(), wrong);
        JET_CHECK(!rejected.IsValid());
        JET_CHECK(engine.Objects().AliveCount() == 0);
        JET_CHECK(engine.Objects().Resolve(rejected) == nullptr);
    }

    sandbox.OnShutdown();
}

JET_TEST("Across a real session the object is built on world open, used during ticks, and "
         "released with the World it belongs to") {
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime engine(MakeTestRuntimeConfig(graphics, &CreateSandbox, 1));
    JET_CHECK(engine.Initialize(Application::ApplicationLaunchDesc{}));

    // The startup World opened, so the project has already named its type and
    // received an instance -- through the ordinary lifecycle, with no test
    // driving the callbacks by hand.
    JET_CHECK(engine.Objects().AliveCount() == 1);
    JET_CHECK(engine.Classes().Count() == 1);

    for (int frame = 0; frame < 3; ++frame) {
        JET_CHECK(engine.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    }
    // Still exactly one, three frames in: a flush that released something it
    // was not asked to would show up here.
    JET_CHECK(engine.Objects().AliveCount() == 1);
    JET_CHECK(engine.Objects().PendingDestroyCount() == 0);

    // A world transition closes the old World and opens a new one, both inside
    // one WorldTransition phase, and that frame's release flush applies the
    // close. One object goes, one arrives, so the count is steady at one --
    // and the identity is not.
    World::WorldDesc next;
    next.name = "SandboxSecond";
    JET_CHECK(engine.RequestOpenWorld(next));
    JET_CHECK(engine.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(engine.Objects().AliveCount() == 1);
    JET_CHECK(engine.Objects().PendingDestroyCount() == 0);

    JET_CHECK(engine.BeginShutdown());
    // Shutdown closed the last World, the project asked for its object's
    // release there, and shutdown applied it. No further frame runs, so this is
    // the only moment left in which it could have been applied -- which is why
    // the session flushes on this path rather than leaving the request standing.
    //
    // The count reaching zero here is the whole point of having a count. A run
    // that ends with the table still holding what the game made is a leak, and
    // the guard can only say so if a clean run leaves nothing behind. An
    // earlier revision of this test asserted the opposite -- one alive, one
    // pending -- and so recorded the defect as if it were the design.
    JET_CHECK(engine.Objects().PendingDestroyCount() == 0);
    JET_CHECK(engine.Objects().AliveCount() == 0);
    JET_CHECK(engine.FinalizeShutdown());
    JET_CHECK(engine.Objects().AliveCount() == 0);
}

JET_TEST("A session that shuts down without ever ticking still leaves nothing alive") {
    // The shortest possible run: open, then close. The startup World's object
    // is created during Initialize and released during BeginShutdown, with no
    // frame in between to carry a flush -- so this is the case that would look
    // fine only because nothing ever had a chance to go wrong.
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime engine(MakeTestRuntimeConfig(graphics, &CreateSandbox, 1));
    JET_CHECK(engine.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(engine.Objects().AliveCount() == 1);

    JET_CHECK(engine.FinalizeShutdown());
    JET_CHECK(engine.Objects().AliveCount() == 0);
    JET_CHECK(engine.Objects().PendingDestroyCount() == 0);
}
