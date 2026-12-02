#include "HeadlessHost.h"

#include <utility>

namespace JetEngine::Tests {

namespace {

EngineRuntime::EngineRuntimeConfig
MakeFactoryConfig(RenderBackend::IRenderBackend& graphics,
                  EngineRuntime::GameInstanceFactory factory,
                  EngineRuntime::RuntimeSessionGeneration sessionGeneration,
                  EngineRuntime::RuntimeFailureInjection failureInjection) {
    EngineRuntime::EngineRuntimeConfig config{};
    config.renderBackend = &graphics;
    config.gameFactory = factory;
    config.sessionGeneration = sessionGeneration;
    config.failureInjection = failureInjection;
    return config;
}

EngineRuntime::EngineRuntimeConfig
MakeSourceConfig(RenderBackend::IRenderBackend& graphics,
                 EngineRuntime::IGameInstanceSource& source,
                 EngineRuntime::RuntimeSessionGeneration generation,
                 Asset::IAssetByteSource* bytes, const Asset::ProjectContentDesc* content) {
    EngineRuntime::EngineRuntimeConfig config{};
    config.renderBackend = &graphics;
    config.gameSource = &source;
    config.sessionGeneration = generation;
    config.assetBytes = bytes;
    config.startupContent = content;
    return config;
}

} // namespace

HeadlessHost::HeadlessHost(EngineRuntime::GameInstanceFactory factory,
                           EngineRuntime::RuntimeSessionGeneration sessionGeneration,
                           EngineRuntime::RuntimeFailureInjection failureInjection)
    : runtime_(MakeFactoryConfig(graphics_, factory, sessionGeneration, failureInjection)) {
}

HeadlessHost::HeadlessHost(EngineRuntime::IGameInstanceSource& source,
                           EngineRuntime::RuntimeSessionGeneration generation,
                           Asset::IAssetByteSource* bytes, const Asset::ProjectContentDesc* content)
    : runtime_(MakeSourceConfig(graphics_, source, generation, bytes, content)) {
}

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

Core::RuntimeResult HeadlessHost::RenderFrame() {
    return runtime_.RenderFrame();
}

Core::RuntimeResult HeadlessHost::RequestOpenWorld(World::WorldDesc desc) {
    return runtime_.RequestOpenWorld(std::move(desc));
}

void HeadlessHost::SetPaused(bool paused) noexcept {
    runtime_.SetPaused(paused);
}
Core::RuntimeResult HeadlessHost::SetTimeDilation(double dilation) {
    return runtime_.SetTimeDilation(dilation);
}

Core::RuntimeResult HeadlessHost::Shutdown() {
    return runtime_.FinalizeShutdown();
}

} // namespace JetEngine::Tests
