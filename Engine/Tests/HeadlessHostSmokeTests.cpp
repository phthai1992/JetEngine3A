#include "TestFramework.h"
#include "DrawableStorage.h"

#include "HeadlessHost.h"
#include "World.h"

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
    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnWorldClosing(World::World&,
                        ObjectRuntime::ObjectCloseAccess closeAccess, EngineRuntime::WorldCloseReason) override {
    
        return {};
    }
    EngineRuntime::GameCleanupResult OnShutdown() override {
    
        return {};
    }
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
    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        viewpoint_ = world.CreateEntity();
        const World::EntityId first = world.CreateEntity();
        const World::EntityId second = world.CreateEntity();
        if (!viewpoint_.IsValid() || !first.IsValid() || !second.IsValid() ||
            !world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(first, true) || !world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(second, true)) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "HeadlessDrawing.WorldOpening",
                                                "Scene entities could not be created.");
        }
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnWorldClosing(World::World&,
                        ObjectRuntime::ObjectCloseAccess closeAccess, EngineRuntime::WorldCloseReason) override {
        viewpoint_ = World::EntityId{};
    
        return {};
    }
    EngineRuntime::GameCleanupResult OnShutdown() override {
    
        return {};
    }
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
        RenderBackend::RenderSurfaceDesc{640, 480, RenderBackend::SurfaceFormat::Unknown, 0, 1}));

    // The double accepts scene submissions here, exercising the full render path.
    host.Graphics().submitStatus = RenderBackend::SubmitStatus::Submitted;
    for (int frame = 0; frame < 10; ++frame) {
        JET_CHECK(host.Tick(1.0 / 60.0));
        JET_CHECK(host.RenderFrame());
    }

    // Direct SubmitScene LSP parity check: valid surface submits with monotonic serial.
    RenderBackend::RenderFrameView frameView{};
    frameView.viewportWidth = 640;
    frameView.viewportHeight = 480;
    frameView.surfaceGeneration = 1;
    frameView.frameNumber = 11;
    frameView.deviceEpoch = host.Graphics().DeviceEpoch();
    std::uint64_t serial = 0;
    const auto submitted = host.Graphics().Submitter().SubmitScene(
        RenderBackend::RenderSceneSubmission{frameView, nullptr, 0, nullptr, 0}, serial);
    JET_CHECK(submitted.status == RenderBackend::SubmitStatus::Submitted);
    JET_CHECK(submitted.result);
    JET_CHECK(serial > 0);

    JET_CHECK(host.UnloadRenderSurface(Application::ReloadReason::Shutdown));
    JET_CHECK(host.Shutdown());
    JET_CHECK(host.Runtime().Session() == EngineRuntime::SessionState::Terminated);
}

} // namespace
