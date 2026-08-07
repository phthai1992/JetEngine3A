#pragma once

#include "IGameInstance.h"
#include "WorldId.h"

#include <cstdint>

namespace JetEngine::Sandbox {

// Project-owned play session. It consumes public Engine contracts only and
// exposes no graphics device, frame, or presentation-surface type -- the
// sample content is drawn by engine-owned code
// (EngineRuntime/Private/BuiltinTriangle, temporary). World population is
// described here, but the World itself is created and destroyed only by the
// engine.
class SandboxGameInstance final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& context) override;
    [[nodiscard]] World::WorldDesc StartupWorld() const override;
    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc& desc) override;
    void OnWorldClosing(World::World& world) noexcept override;
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& context) override;
    void OnShutdown() noexcept override;

    [[nodiscard]] World::WorldId CurrentWorldId() const noexcept { return currentWorldId_; }
    [[nodiscard]] bool IsWorldPlaying() const noexcept { return worldPlaying_; }

private:
    World::WorldId currentWorldId_{0};
    bool worldPlaying_ = false;
};

[[nodiscard]] EngineRuntime::GameInstancePtr CreateSandboxGameInstance();

} // namespace JetEngine::Sandbox
