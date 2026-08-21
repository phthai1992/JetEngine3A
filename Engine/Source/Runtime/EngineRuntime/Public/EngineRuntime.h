#pragma once

#include "ApplicationLaunchDesc.h"
#include "BuildConfig.h"
#include "ClassRegistry.h"
#include "FramePhase.h"
#include "IGameInstance.h"
#include "IGraphicsDevice.h"
#include "InputSnapshot.h"
#include "ObjectTable.h"
#include "ReloadReason.h"
#include "RuntimeDiagnostic.h"
#include "RuntimeFailure.h"
#include "RuntimeLifecycleTypes.h"
#include "RuntimeResult.h"
#include "World.h"
#include "WorldDesc.h"

#include <cstdint>
#include <memory>

namespace JetEngine::EngineRuntime {

// Coordinates one engine session: the play session (IGameInstance), the World
// slot, frame phases, time, and calls into public graphics contracts. The
// private application host owns this object and the referenced graphics
// device, both on the main thread. The play session is created by the project
// factory and owned until FinalizeShutdown; it survives every World this
// engine session opens.
class EngineRuntime final {
public:
    EngineRuntime(GraphicsRHI::IGraphicsDevice& graphicsDevice, GameInstanceFactory gameFactory,
                  RuntimeSessionGeneration sessionGeneration,
                  RuntimeFailureInjection failureInjection = RuntimeFailureInjection{});
    ~EngineRuntime();

    EngineRuntime(const EngineRuntime&) = delete;
    EngineRuntime& operator=(const EngineRuntime&) = delete;

    [[nodiscard]] Core::RuntimeResult Initialize(const Application::ApplicationLaunchDesc& launch);
    [[nodiscard]] Core::RuntimeResult LoadRenderSurface(Application::ReloadReason reason,
                                                        GraphicsRHI::RenderSurfaceDesc surface);
    [[nodiscard]] Core::RuntimeResult Tick(double realDeltaSeconds,
                                           const Application::InputSnapshot& input);
    [[nodiscard]] Core::RuntimeResult RenderFrame();
    [[nodiscard]] Core::RuntimeResult BeginShutdown();
    [[nodiscard]] Core::RuntimeResult UnloadRenderSurface(Application::ReloadReason reason);
    [[nodiscard]] Core::RuntimeResult FinalizeShutdown();

    // World -- the new operation. A request never applies immediately; it is
    // applied at the start of the next frame's WorldTransition phase. A second
    // request recorded before the pending one is applied replaces it.
    [[nodiscard]] Core::RuntimeResult RequestOpenWorld(World::WorldDesc desc);
    // Null between worlds and before the first successful open.
    [[nodiscard]] World::World* CurrentWorld() noexcept;

    // Objects -- the session's one object table and one class registry
    // (ADR-0011). Both are owned by this session and live for all of it; a
    // caller borrows them for the call and must not retain either past the
    // session. There is no ambient table: a game reaches these through the
    // EngineRuntime reference GameInstanceContext already carries, and a test
    // that wants an unrelated object graph constructs its own table instead.
    //
    // The table's pending destructions are flushed by this session as step 1
    // of the DeferredRelease phase; a caller must not flush it itself.
    [[nodiscard]] ObjectRuntime::ObjectTable& Objects() noexcept;
    [[nodiscard]] ObjectRuntime::ClassRegistry& Classes() noexcept;

    // Time control. Affects only the scaled delta (FrameTime::deltaSeconds);
    // FrameTime::realDeltaSeconds is never affected by either control.
    void SetPaused(bool paused) noexcept;
    void SetTimeDilation(double dilation) noexcept;

    [[nodiscard]] SessionState Session() const noexcept;
    [[nodiscard]] SurfaceState Surface() const noexcept;
    [[nodiscard]] bool CanTick() const noexcept;
    [[nodiscard]] bool CanRender() const noexcept;

    [[nodiscard]] RuntimeSessionGeneration SessionGeneration() const noexcept;
    [[nodiscard]] std::uint64_t SurfaceGeneration() const noexcept;
    // The identity of the current World, or 0 when no World is open.
    [[nodiscard]] std::uint64_t GameWorldId() const noexcept;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    [[nodiscard]] const Core::DiagnosticRecorder& Diagnostics() const noexcept;
#endif

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace JetEngine::EngineRuntime
