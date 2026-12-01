#pragma once

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "InputSnapshot.h"
#include "NullRenderBackend.h"
#include "ReloadReason.h"
#include "WorldDesc.h"

namespace JetEngine::Tests {

// Test-only host proving EngineRuntime does not depend on the platform or
// graphics backend implementation. Drives the complete lifecycle -- initialize,
// update, surface load/unload, World transitions, pause, and shutdown -- using
// only public Engine contracts and a non-rendering backend stand-in, with no GPU
// and no windowing system. Must never link into a shipping target.
class HeadlessHost final {
public:
    HeadlessHost(EngineRuntime::GameInstanceFactory factory,
                 EngineRuntime::RuntimeSessionGeneration sessionGeneration,
                 EngineRuntime::RuntimeFailureInjection failureInjection =
                     EngineRuntime::RuntimeFailureInjection());
    HeadlessHost(EngineRuntime::IGameInstanceSource& source,
                 EngineRuntime::RuntimeSessionGeneration sessionGeneration,
                 Asset::IAssetByteSource* bytes = nullptr,
                 const Asset::ProjectContentDesc* content = nullptr);

    [[nodiscard]] Core::RuntimeResult Initialize(const Application::ApplicationLaunchDesc& launch);
    [[nodiscard]] Core::RuntimeResult LoadRenderSurface(Application::ReloadReason reason,
                                                        RenderBackend::RenderSurfaceDesc surface);
    [[nodiscard]] Core::RuntimeResult UnloadRenderSurface(Application::ReloadReason reason);
    [[nodiscard]] Core::RuntimeResult Tick(double realDeltaSeconds,
                                           const Application::InputSnapshot& input = {});
    [[nodiscard]] Core::RuntimeResult RenderFrame();
    [[nodiscard]] Core::RuntimeResult RequestOpenWorld(World::WorldDesc desc);
    void SetPaused(bool paused) noexcept;
    [[nodiscard]] Core::RuntimeResult SetTimeDilation(double dilation);
    [[nodiscard]] Core::RuntimeResult Shutdown();

    [[nodiscard]] EngineRuntime::EngineRuntime& Runtime() noexcept {
        return runtime_;
    }
    [[nodiscard]] NullRenderBackend& Graphics() noexcept {
        return graphics_;
    }

private:
    NullRenderBackend graphics_;
    EngineRuntime::EngineRuntime runtime_;
};

} // namespace JetEngine::Tests
