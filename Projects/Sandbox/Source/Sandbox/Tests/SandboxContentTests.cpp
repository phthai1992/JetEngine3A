#include "TestFramework.h"
#include "CookedFixtureSource.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "SandboxGameInstance.h"
#include "../Private/SandboxGameplayPrototypes.h"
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
namespace {
using namespace JetEngine;
JET_TEST(
    "Sandbox consumes selected cooked content through actual runtime World open close and reset") {
    Tests::CookedFixtureSource bytes;
    Tests::FixtureProjectRecords content("Sandbox");
    Tests::NullRenderBackend graphics;
    for (std::uint64_t session = 401; session < 403; ++session) {
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &Sandbox::CreateSandboxGameInstance, session,
                                             EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                             &content.descriptor));
        JET_CHECK(runtime.Initialize({}));
        JET_CHECK(runtime.CurrentWorld() != nullptr);
        auto replacement = World::WorldDesc{};
        replacement.name = "ReloadContent";
        JET_CHECK(runtime.RequestOpenWorld(replacement));
        JET_CHECK(runtime.Tick(0.01, {}));
        JET_CHECK(runtime.FinalizeShutdown());
        JET_CHECK(runtime.CurrentWorld() == nullptr);
    }
}

JET_TEST("Sandbox concrete mover and target have independent input time and placement") {
    World::World world(World::WorldId{8101}, 1);
    Sandbox::Prototypes::InputMover mover(world), untouched(world);
    Sandbox::Prototypes::TimeTarget target(world), otherTarget(world);
    Application::InputSnapshot input{};
    input.down = Application::ToInputButtonMask(Application::InputButton::D);
    Application::FrameTime time{};
    time.deltaSeconds = 0.25;
    JET_CHECK(mover.Step(world, input, time));
    JET_CHECK(target.Step(world, time));
    Math::Transform local = Math::Transform::Identity();
    JET_CHECK(world.GetLocalTransform(mover.Entity(), local));
    JET_CHECK(std::fabs(static_cast<float>(local.translation.x) - 0.75f) < 0.0001f);
    JET_CHECK(world.GetLocalTransform(untouched.Entity(), local));
    JET_CHECK(static_cast<float>(local.translation.x) == 0);
    JET_CHECK(world.GetLocalTransform(target.Entity(), local));
    JET_CHECK(std::fabs(static_cast<float>(local.translation.y) - 0.5f) < 0.0001f);
    JET_CHECK(target.Elapsed() == 0.25);
    JET_CHECK(otherTarget.Elapsed() == 0);
    time.paused = true;
    JET_CHECK(mover.Step(world, input, time));
    JET_CHECK(target.Step(world, time));
    JET_CHECK(target.Elapsed() == 0.25);
    time.paused = false;
    time.deltaSeconds = 0;
    JET_CHECK(mover.Step(world, input, time));
    JET_CHECK(target.Step(world, time));
    JET_CHECK(world.GetLocalTransform(mover.Entity(), local));
    JET_CHECK(std::fabs(static_cast<float>(local.translation.x) - 0.75f) < 0.0001f);
}

JET_TEST("Sandbox prototypes expose manual removal and stale World coordination needs") {
    Tests::CookedFixtureSource bytes;
    Tests::FixtureProjectRecords content("Sandbox");
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &Sandbox::CreateSandboxGameInstance, 811,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &content.descriptor));
    JET_CHECK(runtime.Initialize({}));
    auto& world = *runtime.CurrentWorld();
    const auto baseline = world.AliveEntityCount();
    Sandbox::Prototypes::InputMover mover(world);
    Sandbox::Prototypes::TimeTarget target(world);
    JET_CHECK(world.AliveEntityCount() == baseline + 2);
    JET_CHECK(mover.Remove(world));
    JET_CHECK(mover.Remove(world));
    JET_CHECK(target.Remove(world));
    JET_CHECK(world.IsAlive(mover.Entity()));
    JET_CHECK(world.PendingDestroyCount() == 2);
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(world.AliveEntityCount() == baseline);
    JET_CHECK(!mover.Remove(world));
    Sandbox::Prototypes::TimeTarget outgoing(world);
    World::WorldDesc next;
    next.name = "PrototypeReplacement";
    JET_CHECK(runtime.RequestOpenWorld(next));
    JET_CHECK(runtime.Tick(0, {}));
    Application::FrameTime time{};
    time.deltaSeconds = 0.25;
    JET_CHECK(!outgoing.Step(*runtime.CurrentWorld(), time));
    JET_CHECK(outgoing.Elapsed() == 0);
    JET_CHECK(runtime.CurrentWorld()->AliveEntityCount() == baseline);
    JET_CHECK(runtime.FinalizeShutdown());
}
}
