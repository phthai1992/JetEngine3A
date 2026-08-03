#include "SandboxGameModule.h"

#include "TriangleRenderer.h"

#include <atomic>

namespace JetEngine::Sandbox {
namespace {
std::atomic<std::uint64_t> NextWorldId{1};
}

SandboxGameModule::SandboxGameModule() = default;
SandboxGameModule::~SandboxGameModule() { OnStop(); }

Core::RuntimeResult SandboxGameModule::OnStart(const EngineRuntime::GameStartupContext& context) {
    if (world_) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "Sandbox.OnStart", "Sandbox World already exists.");
    }
    graphics_ = &context.graphicsDevice;
    world_ = std::make_unique<GameFramework::World>(GameFramework::WorldId{NextWorldId.fetch_add(1)});
    renderer_ = std::make_unique<Private::TriangleRenderer>();
    world_->BeginPlay();
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult SandboxGameModule::OnRenderSurfaceLoaded(
    const EngineRuntime::GameRenderSurfaceContext& context) {
    if (!world_ || !world_->IsPlaying() || !graphics_ || !renderer_) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                            "Sandbox.SurfaceLoaded", "Sandbox World is not playing.");
    }
    auto result = rendererInitialized_ ? renderer_->LoadSurface(context.surface)
                                       : renderer_->Initialize(*graphics_, context.surface);
    if (result) { rendererInitialized_ = true; }
    return result;
}

Core::RuntimeResult SandboxGameModule::OnTick(const EngineRuntime::GameTickContext&) {
    return world_ && world_->IsPlaying()
        ? Core::RuntimeResult::Success()
        : Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                       "Sandbox.Tick", "Sandbox World is not playing.");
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

void SandboxGameModule::OnStop() noexcept {
    if (world_) { world_->EndPlay(); }
    if (renderer_) { renderer_->Shutdown(); }
    rendererInitialized_ = false;
    graphics_ = nullptr;
    renderer_.reset();
    world_.reset();
}

GameFramework::WorldId SandboxGameModule::CurrentWorldId() const noexcept {
    return world_ ? world_->Id() : GameFramework::WorldId{0};
}

bool SandboxGameModule::IsWorldPlaying() const noexcept { return world_ && world_->IsPlaying(); }

std::uint64_t SandboxGameModule::StableWorldId() const noexcept {
    return CurrentWorldId().Value();
}

EngineRuntime::GameRuntimeClientPtr CreateSandboxGameModule() {
    return std::make_unique<SandboxGameModule>();
}

} // namespace JetEngine::Sandbox
