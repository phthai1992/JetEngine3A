#include "HeadlessHost.h"

#include <utility>

namespace JetEngine::Tests {

HeadlessHost::HeadlessHost(EngineRuntime::GameInstanceFactory factory,
                           EngineRuntime::RuntimeSessionGeneration sessionGeneration,
                           EngineRuntime::RuntimeFailureInjection failureInjection)
    : runtime_(graphics_, factory, sessionGeneration, failureInjection) {}

HeadlessHost::HeadlessHost(EngineRuntime::IGameInstanceSource& source,
                           EngineRuntime::RuntimeSessionGeneration generation,
                           Asset::IAssetByteSource* bytes,
                           const Asset::ProjectContentDesc* content)
    : runtime_(graphics_, source, generation, EngineRuntime::RuntimeFailureInjection{}, bytes,
               content) {}

Core::RuntimeResult HeadlessHost::Initialize(const Application::ApplicationLaunchDesc& launch) {
    return runtime_.Initialize(launch);
}

Core::RuntimeResult HeadlessHost::LoadRenderSurface(Application::ReloadReason reason,
                                                    RenderBackend::RenderSurfaceDesc surface) {
    return runtime_.LoadRenderSurface(reason, std::move(surface));
}

Core::RuntimeResult HeadlessHost::UnloadRenderSurface(Application::ReloadReason reason) {
    return runtime_.UnloadRenderSurface(reason);
}

Core::RuntimeResult HeadlessHost::Tick(double realDeltaSeconds,
                                       const Application::InputSnapshot& input) {
    return runtime_.Tick(realDeltaSeconds, input);
}

Core::RuntimeResult HeadlessHost::RenderFrame() { return runtime_.RenderFrame(); }

Core::RuntimeResult HeadlessHost::RequestOpenWorld(World::WorldDesc desc) {
    return runtime_.RequestOpenWorld(std::move(desc));
}

void HeadlessHost::SetPaused(bool paused) noexcept { runtime_.SetPaused(paused); }
Core::RuntimeResult HeadlessHost::SetTimeDilation(double dilation) {
    return runtime_.SetTimeDilation(dilation);
}

Core::RuntimeResult HeadlessHost::Shutdown() { return runtime_.FinalizeShutdown(); }

} // namespace JetEngine::Tests
