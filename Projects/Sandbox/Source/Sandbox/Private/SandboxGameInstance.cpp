#include "SandboxGameInstance.h"

#include "World.h"

#include <memory>

namespace JetEngine::Sandbox {

Core::RuntimeResult SandboxGameInstance::OnInit(const EngineRuntime::GameInstanceContext&) {
    return Core::RuntimeResult::Success();
}

World::WorldDesc SandboxGameInstance::StartupWorld() const {
    World::WorldDesc desc;
    desc.name = "SandboxStartup";
    return desc;
}

Core::RuntimeResult SandboxGameInstance::OnWorldOpening(World::World& world,
                                                         const World::WorldDesc&) {
    currentWorldId_ = world.Id();
    worldPlaying_ = true;
    return Core::RuntimeResult::Success();
}

void SandboxGameInstance::OnWorldClosing(World::World&) noexcept {
    worldPlaying_ = false;
    currentWorldId_ = World::WorldId{0};
}

Core::RuntimeResult SandboxGameInstance::OnTick(const EngineRuntime::GameUpdateContext&) {
    return worldPlaying_ ? Core::RuntimeResult::Success()
                         : Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                        "Sandbox.Tick",
                                                        "Sandbox World is not playing.");
}

void SandboxGameInstance::OnShutdown() noexcept {}

EngineRuntime::GameInstancePtr CreateSandboxGameInstance() {
    return std::make_unique<SandboxGameInstance>();
}

} // namespace JetEngine::Sandbox
