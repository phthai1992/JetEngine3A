#include "SandboxGameModule.h"

#include "TriangleRenderer.h"
#include "World.h"

namespace JetEngine::Sandbox {

SandboxGameModule::SandboxGameModule() = default;
SandboxGameModule::~SandboxGameModule() { OnShutdown(); }

Core::RuntimeResult SandboxGameModule::OnInit(const EngineRuntime::GameInstanceContext& context) {
    graphics_ = &context.graphicsDevice;
    renderer_ = std::make_unique<Private::TriangleRenderer>();
    return Core::RuntimeResult::Success();
}

World::WorldDesc SandboxGameModule::StartupWorld() const {
    World::WorldDesc desc;
    desc.name = "SandboxStartup";
    return desc;
}

Core::RuntimeResult SandboxGameModule::OnWorldOpening(World::World& world,
                                                       const World::WorldDesc&) {
    currentWorldId_ = world.Id();
    worldPlaying_ = true;
    return Core::RuntimeResult::Success();
}

void SandboxGameModule::OnWorldClosing(World::World&) noexcept {
    worldPlaying_ = false;
    currentWorldId_ = World::WorldId{0};
}

Core::RuntimeResult SandboxGameModule::OnTick(const EngineRuntime::GameUpdateContext&) {
    return worldPlaying_ ? Core::RuntimeResult::Success()
                         : Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                        "Sandbox.Tick",
                                                        "Sandbox World is not playing.");
}

void SandboxGameModule::OnShutdown() noexcept {
    if (renderer_) { renderer_->Shutdown(); }
    rendererInitialized_ = false;
    graphics_ = nullptr;
    renderer_.reset();
}

Core::RuntimeResult SandboxGameModule::OnRenderSurfaceLoaded(
    const EngineRuntime::GameRenderSurfaceContext& context) {
    if (!worldPlaying_ || !graphics_ || !renderer_) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                            "Sandbox.SurfaceLoaded", "Sandbox World is not playing.");
    }
    auto result = rendererInitialized_ ? renderer_->LoadSurface(context.surface)
                                       : renderer_->Initialize(*graphics_, context.surface);
    if (result) { rendererInitialized_ = true; }
    return result;
}

Core::RuntimeResult SandboxGameModule::OnRenderFrame(EngineRuntime::GameRenderContext& context) {
    return renderer_ ? renderer_->Render(context.frame)
                     : Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                    "Sandbox.Render", "Renderer is not initialized.");
}

void SandboxGameModule::OnRenderSurfaceUnloading(
    const EngineRuntime::GameRenderSurfaceContext& context) noexcept {
    if (renderer_) { renderer_->UnloadSurface(context.surface.generation); }
}

EngineRuntime::GameInstancePtr CreateSandboxGameModule() {
    return std::make_unique<SandboxGameModule>();
}

} // namespace JetEngine::Sandbox
