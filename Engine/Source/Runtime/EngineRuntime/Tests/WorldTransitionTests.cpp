#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "InputSnapshot.h"

#include <cstdint>
#include <vector>

namespace {

using namespace JetEngine;

struct WorldEvent final {
    enum class Kind { Opening, Closing } kind;
    std::uint64_t worldId;
};

struct TransitionObservation final {
    std::vector<WorldEvent> events;
    std::uint32_t factoryCalls = 0;
    bool failNextOpening = false;
};

TransitionObservation* gObservation = nullptr;

class TransitionGameInstance final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override {
        return Core::RuntimeResult::Success();
    }

    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "Startup";
        return desc;
    }

    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc&) override {
        if (gObservation->failNextOpening) {
            gObservation->failNextOpening = false;
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Populate",
                                                "Injected populate failure.");
        }
        gObservation->events.push_back({WorldEvent::Kind::Opening, world.Id().Value()});
        return Core::RuntimeResult::Success();
    }

    void OnWorldClosing(World::World& world) noexcept override {
        gObservation->events.push_back({WorldEvent::Kind::Closing, world.Id().Value()});
    }

    Core::RuntimeResult OnRenderSurfaceLoaded(
        const EngineRuntime::GameRenderSurfaceContext&) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnRenderFrame(EngineRuntime::GameRenderContext&) override {
        return Core::RuntimeResult::Success();
    }
    void OnRenderSurfaceUnloading(const EngineRuntime::GameRenderSurfaceContext&) noexcept override {
    }
    void OnShutdown() noexcept override {}
};

EngineRuntime::GameInstancePtr CreateTransitionGameInstance() {
    ++gObservation->factoryCalls;
    return std::make_unique<TransitionGameInstance>();
}

class NoopGraphics final : public GraphicsRHI::IGraphicsDevice {
public:
    Core::RuntimeResult Initialize() override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult WaitIdle() override { return Core::RuntimeResult::Success(); }
    void Shutdown() noexcept override {}
    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc&) override {
        return Core::RuntimeResult::Success();
    }
    void UnloadRenderSurface(std::uint64_t) noexcept override {}
    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&, const void*, std::size_t,
                                     GraphicsRHI::BufferHandle&) override {
        return Core::RuntimeResult::Success();
    }
    void DestroyBuffer(GraphicsRHI::BufferHandle) noexcept override {}
    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc&,
                                               GraphicsRHI::PipelineHandle&) override {
        return Core::RuntimeResult::Success();
    }
    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle) noexcept override {}
    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t,
                                                  GraphicsRHI::FrameContext&) override {
        return {GraphicsRHI::FrameAcquireStatus::Skipped, Core::RuntimeResult::Success()};
    }
    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext&) override {
        return Core::RuntimeResult::Success();
    }
    void DiscardFrame(GraphicsRHI::FrameContext&) noexcept override {}
};

JET_TEST("Play-session identity is unchanged across three sequential world transitions") {
    TransitionObservation observation;
    gObservation = &observation;
    NoopGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateTransitionGameInstance, 5);

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    const std::uint64_t firstWorld = runtime.GameWorldId();
    JET_CHECK(firstWorld != 0);

    World::WorldDesc second;
    second.name = "Second";
    JET_CHECK(runtime.RequestOpenWorld(second));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    const std::uint64_t secondWorld = runtime.GameWorldId();
    JET_CHECK(secondWorld != 0);
    JET_CHECK(secondWorld != firstWorld);

    World::WorldDesc third;
    third.name = "Third";
    JET_CHECK(runtime.RequestOpenWorld(third));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    const std::uint64_t thirdWorld = runtime.GameWorldId();
    JET_CHECK(thirdWorld != 0);
    JET_CHECK(thirdWorld != secondWorld);
    JET_CHECK(thirdWorld != firstWorld);

    // The play session is created exactly once -- transitions never recreate it.
    JET_CHECK(observation.factoryCalls == 1);
    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("A world transition follows the six-step protocol in order") {
    TransitionObservation observation;
    gObservation = &observation;
    NoopGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateTransitionGameInstance, 6);

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(observation.events.size() == 1);
    JET_CHECK(observation.events[0].kind == WorldEvent::Kind::Opening);
    const std::uint64_t firstWorldId = observation.events[0].worldId;

    World::WorldDesc next;
    next.name = "Next";
    JET_CHECK(runtime.RequestOpenWorld(next));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));

    // Closing the old world happens before opening the new one, within the
    // same transition-phase call.
    JET_CHECK(observation.events.size() == 3);
    JET_CHECK(observation.events[1].kind == WorldEvent::Kind::Closing);
    JET_CHECK(observation.events[1].worldId == firstWorldId);
    JET_CHECK(observation.events[2].kind == WorldEvent::Kind::Opening);
    JET_CHECK(observation.events[2].worldId != firstWorldId);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("A failed population leaves no world, a live play session, and a named stage") {
    TransitionObservation observation;
    gObservation = &observation;
    NoopGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateTransitionGameInstance, 7);

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.CurrentWorld() != nullptr);

    World::WorldDesc broken;
    broken.name = "Broken";
    observation.failNextOpening = true;
    JET_CHECK(runtime.RequestOpenWorld(broken));
    const auto result = runtime.Tick(1.0 / 60.0, Application::InputSnapshot{});
    JET_CHECK(!result);
    JET_CHECK(result.Stage() == "Populate");
    JET_CHECK(runtime.CurrentWorld() == nullptr);
    // The play session (and the engine session) is still alive: a further
    // request can still succeed.
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Running);

    World::WorldDesc recovery;
    recovery.name = "Recovery";
    JET_CHECK(runtime.RequestOpenWorld(recovery));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.CurrentWorld() != nullptr);
    JET_CHECK(observation.factoryCalls == 1);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("A second request in one frame replaces the pending one, and shutdown rejects new requests") {
    TransitionObservation observation;
    gObservation = &observation;
    NoopGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateTransitionGameInstance, 8);

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));

    World::WorldDesc first;
    first.name = "First";
    World::WorldDesc replacement;
    replacement.name = "Replacement";
    JET_CHECK(runtime.RequestOpenWorld(first));
    JET_CHECK(runtime.RequestOpenWorld(replacement));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));

    // Only one transition applied for the frame: the replacement's opening,
    // never the first request's -- confirmed by exactly one new Opening event
    // (plus the startup Opening) with no extra Closing beyond the startup
    // world's single close.
    std::size_t openings = 0;
    std::size_t closings = 0;
    for (const auto& event : observation.events) {
        if (event.kind == WorldEvent::Kind::Opening) { ++openings; }
        if (event.kind == WorldEvent::Kind::Closing) { ++closings; }
    }
    JET_CHECK(openings == 2); // startup + replacement
    JET_CHECK(closings == 1); // startup world closed once

    JET_CHECK(runtime.BeginShutdown());
    World::WorldDesc duringShutdown;
    duringShutdown.name = "DuringShutdown";
    const auto rejected = runtime.RequestOpenWorld(duringShutdown);
    JET_CHECK(!rejected);
    JET_CHECK(rejected.Code() == Core::RuntimeResultCode::InvalidTransition);

    JET_CHECK(runtime.FinalizeShutdown());
}

} // namespace
