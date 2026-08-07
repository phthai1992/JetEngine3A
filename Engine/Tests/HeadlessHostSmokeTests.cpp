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
    void OnWorldClosing(World::World&) noexcept override {}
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

EngineRuntime::GameInstancePtr CreateMinimalGameInstance() {
    return std::make_unique<MinimalGameInstance>();
}

JET_TEST("HeadlessHost drives initialize, update, and shutdown with no graphics device") {
    Tests::HeadlessHost host(&CreateMinimalGameInstance, 1);
    JET_CHECK(host.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(host.Runtime().CurrentWorld() != nullptr);
    JET_CHECK(host.Tick(1.0 / 60.0));
    JET_CHECK(host.Shutdown());
    JET_CHECK(host.Runtime().Session() == EngineRuntime::SessionState::Terminated);
}

} // namespace
