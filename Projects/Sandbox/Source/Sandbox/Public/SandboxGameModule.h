#pragma once

#include "IGameInstance.h"
#include "WorldId.h"

#include <cstdint>
#include <memory>

namespace JetEngine::Sandbox {

namespace Private { class TriangleRenderer; }

// Project-owned play session. It consumes public Engine contracts only; its
// renderer stays private to Sandbox and is owned for one runtime session.
// World population is described here, but the World itself is created and
// destroyed only by the engine.
class SandboxGameModule final : public EngineRuntime::IGameInstance {
public:
    SandboxGameModule();
    ~SandboxGameModule() override;

    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& context) override;
    [[nodiscard]] World::WorldDesc StartupWorld() const override;
    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc& desc) override;
    void OnWorldClosing(World::World& world) noexcept override;
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& context) override;
    void OnShutdown() noexcept override;

    Core::RuntimeResult OnRenderSurfaceLoaded(
        const EngineRuntime::GameRenderSurfaceContext& context) override;
    Core::RuntimeResult OnRenderFrame(EngineRuntime::GameRenderContext& context) override;
    void OnRenderSurfaceUnloading(
        const EngineRuntime::GameRenderSurfaceContext& context) noexcept override;

    [[nodiscard]] World::WorldId CurrentWorldId() const noexcept { return currentWorldId_; }
    [[nodiscard]] bool IsWorldPlaying() const noexcept { return worldPlaying_; }

private:
    GraphicsRHI::IGraphicsDevice* graphics_ = nullptr;
    std::unique_ptr<Private::TriangleRenderer> renderer_;
    bool rendererInitialized_ = false;
    World::WorldId currentWorldId_{0};
    bool worldPlaying_ = false;
};

[[nodiscard]] EngineRuntime::GameInstancePtr CreateSandboxGameModule();

} // namespace JetEngine::Sandbox
