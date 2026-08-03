#pragma once

#include "IGameRuntimeClient.h"
#include "World.h"

#include <cstdint>
#include <memory>

namespace JetEngine::Sandbox {

namespace Private { class TriangleRenderer; }

// Project-owned game client. It consumes public Engine/Framework contracts only;
// its renderer stays private to Sandbox and is owned for one runtime session.
class SandboxGameModule final : public EngineRuntime::IGameRuntimeClient {
public:
    SandboxGameModule();
    ~SandboxGameModule() override;

    Core::RuntimeResult OnStart(const EngineRuntime::GameStartupContext& context) override;
    Core::RuntimeResult OnRenderSurfaceLoaded(const EngineRuntime::GameRenderSurfaceContext& context) override;
    Core::RuntimeResult OnTick(const EngineRuntime::GameTickContext& context) override;
    Core::RuntimeResult OnRenderFrame(EngineRuntime::GameRenderContext& context) override;
    void OnRenderSurfaceUnloading(const EngineRuntime::GameRenderSurfaceContext& context) noexcept override;
    void OnStop() noexcept override;
    [[nodiscard]] std::uint64_t StableWorldId() const noexcept override;

    [[nodiscard]] GameFramework::WorldId CurrentWorldId() const noexcept;
    [[nodiscard]] bool IsWorldPlaying() const noexcept;

private:
    GraphicsRHI::IGraphicsDevice* graphics_ = nullptr;
    std::unique_ptr<GameFramework::World> world_;
    std::unique_ptr<Private::TriangleRenderer> renderer_;
    bool rendererInitialized_ = false;
};

[[nodiscard]] EngineRuntime::GameRuntimeClientPtr CreateSandboxGameModule();

} // namespace JetEngine::Sandbox
