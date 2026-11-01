#include "TestFramework.h"

#include "HeadlessHost.h"

#include <memory>

namespace {

using namespace JetEngine;

class MinimalGameInstance final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override {
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "Headless";
        return desc;
    }
    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&) override {
        return Core::RuntimeResult::Success();
    }
    void OnWorldClosing(World::World&, ObjectRuntime::ObjectCloseAccess closeAccess) noexcept override {}
    void OnShutdown() noexcept override {}
};

EngineRuntime::GameInstancePtr CreateMinimalGameInstance() {
    return std::make_unique<MinimalGameInstance>();
}

// A game that exercises the whole render seam -- drawable marks and a
// reported viewpoint -- against a host with no GPU at all.
class DrawingGameInstance final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override {
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "HeadlessDrawing";
        return desc;
    }
    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc&) override {
        viewpoint_ = world.CreateEntity();
        const World::EntityId first = world.CreateEntity();
        const World::EntityId second = world.CreateEntity();
        if (!viewpoint_.IsValid() || !first.IsValid() || !second.IsValid() ||
            !world.SetDrawable(first, true) || !world.SetDrawable(second, true)) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "HeadlessDrawing.WorldOpening",
                                                "Scene entities could not be created.");
        }
        return Core::RuntimeResult::Success();
    }
    void OnWorldClosing(World::World&, ObjectRuntime::ObjectCloseAccess closeAccess) noexcept override { viewpoint_ = World::EntityId{}; }
    void OnShutdown() noexcept override {}
    [[nodiscard]] EngineRuntime::ViewpointDesc CurrentViewpoint() const override {
        EngineRuntime::ViewpointDesc viewpoint{};
        viewpoint.entity = viewpoint_;
        return viewpoint;
    }

private:
    World::EntityId viewpoint_{};
};

EngineRuntime::GameInstancePtr CreateDrawingGameInstance() {
    return std::make_unique<DrawingGameInstance>();
}

JET_TEST("HeadlessHost drives initialize, update, and shutdown with no graphics device") {
    Tests::HeadlessHost host(&CreateMinimalGameInstance, 1);
    JET_CHECK(host.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(host.Runtime().CurrentWorld() != nullptr);
    JET_CHECK(host.Tick(1.0 / 60.0));
    JET_CHECK(host.Shutdown());
    JET_CHECK(host.Runtime().Session() == EngineRuntime::SessionState::Terminated);
}

JET_TEST("The no-GPU host completes frames and shuts down cleanly with the render path present") {
    // FR-019's explicit case: drawable entities and a reported viewpoint must
    // not require a GPU. With no surface, RenderFrame skips presentation, the
    // snapshot machinery still cycles, and shutdown stays clean.
    Tests::HeadlessHost host(&CreateDrawingGameInstance, 2);
    JET_CHECK(host.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(host.Runtime().CurrentWorld() != nullptr);
    for (int frame = 0; frame < 10; ++frame) {
        JET_CHECK(host.Tick(1.0 / 60.0));
        JET_CHECK(host.RenderFrame());
    }
    JET_CHECK(host.Shutdown());
    JET_CHECK(host.Runtime().Session() == EngineRuntime::SessionState::Terminated);
}

JET_TEST("The no-GPU host completes frames and shuts down with no depth resource at all") {
    // FR-007 explicitly: a device with no rendering lends no depth target, and
    // that is the feature, not a gap. Every depth behaviour is skipped, the
    // frame is still valid, and the whole render path completes and shuts down
    // exactly as it did before depth existed.
    Tests::HeadlessHost host(&CreateDrawingGameInstance, 3);
    JET_CHECK(host.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(host.LoadRenderSurface(
        Application::ReloadReason::InitialLoad,
        GraphicsRHI::RenderSurfaceDesc{640, 480, GraphicsRHI::GraphicsFormat::Unknown, 0, 1}));

    // The double hands out real frames here, so the render path runs on frames
    // it actually leased rather than on skipped ones.
    host.Graphics().acquireStatus = GraphicsRHI::FrameAcquireStatus::Ready;
    for (int frame = 0; frame < 10; ++frame) {
        JET_CHECK(host.Tick(1.0 / 60.0));
        JET_CHECK(host.RenderFrame());
    }

    // What those frames carried, asserted at the source: a valid frame with a
    // valid colour target and no depth target whatsoever.
    GraphicsRHI::FrameContext frame{};
    const auto acquired = host.Graphics().AcquireFrame(11, frame);
    JET_CHECK(acquired.IsReady());
    JET_CHECK(frame.IsValid());
    JET_CHECK(frame.renderTarget.IsValid());
    JET_CHECK(!frame.depthTarget.IsValid());
    JET_CHECK(host.Graphics().SubmitFrame(frame));
    JET_CHECK(!frame.depthTarget.IsValid());

    JET_CHECK(host.UnloadRenderSurface(Application::ReloadReason::Shutdown));
    JET_CHECK(host.Shutdown());
    JET_CHECK(host.Runtime().Session() == EngineRuntime::SessionState::Terminated);
}

} // namespace
