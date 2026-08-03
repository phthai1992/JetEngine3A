#pragma once

#include "RuntimeLifecycleTypes.h"
#include "RuntimeResult.h"

#include <cstdint>

namespace JetEngine::EngineRuntime {

// Project-owned behavior exposed to EngineRuntime through engine-only public types.
//
// EngineRuntime owns exactly one client for a RuntimeSession. All callbacks execute
// serially on the application main thread. Context references are borrowed only for
// the duration of their callback and must not be retained. OnStart/OnStop bracket
// the game session; surface callbacks may repeat without another OnStart, preserving
// project-owned game state across resize. During full shutdown, OnStop is invoked
// before OnRenderSurfaceUnloading(Shutdown), then the client is destroyed after
// surface-independent runtime services have finished their ordered cleanup.
class IGameRuntimeClient {
public:
    virtual ~IGameRuntimeClient() = default;

    IGameRuntimeClient(const IGameRuntimeClient&) = delete;
    IGameRuntimeClient& operator=(const IGameRuntimeClient&) = delete;
    IGameRuntimeClient(IGameRuntimeClient&&) = delete;
    IGameRuntimeClient& operator=(IGameRuntimeClient&&) = delete;

    // Called once after required engine services are available. A failure prevents
    // tick/render callbacks and is followed by cleanup of completed stages.
    [[nodiscard]] virtual Core::RuntimeResult OnStart(const GameStartupContext& context) = 0;

    // Called for the initial surface and for each usable replacement surface.
    [[nodiscard]] virtual Core::RuntimeResult OnRenderSurfaceLoaded(
        const GameRenderSurfaceContext& context) = 0;

    // Called only while the runtime is Running, before render extraction/submission.
    [[nodiscard]] virtual Core::RuntimeResult OnTick(const GameTickContext& context) = 0;

    // Called only after the matching tick and with one call-scoped frame context.
    [[nodiscard]] virtual Core::RuntimeResult OnRenderFrame(GameRenderContext& context) = 0;

    // Must be idempotent and safe after a partial surface load. Resize and render-
    // target changes do not end the game session or replace project-owned World state.
    virtual void OnRenderSurfaceUnloading(const GameRenderSurfaceContext& context) noexcept = 0;

    // Ends game/World play before graphics surface release. Must be idempotent and
    // safe during reverse-order cleanup after partial startup.
    virtual void OnStop() noexcept = 0;

    // Stable identifier for observable session/reload evidence. Non-World game
    // clients may retain the default zero value.
    [[nodiscard]] virtual std::uint64_t StableWorldId() const noexcept { return 0; }

protected:
    IGameRuntimeClient() = default;
};

using GameRuntimeClientPtr = Core::Owned<IGameRuntimeClient>;
using GameRuntimeClientFactory = GameRuntimeClientPtr (*)();

} // namespace JetEngine::EngineRuntime
