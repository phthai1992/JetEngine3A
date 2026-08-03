#pragma once

#include "ApplicationLaunchDesc.h"
#include "BuildConfig.h"
#include "IGameRuntimeClient.h"
#include "IGraphicsDevice.h"
#include "InputSnapshot.h"
#include "ReloadReason.h"
#include "RuntimeDiagnostic.h"
#include "RuntimeLifecycleTypes.h"
#include "RuntimeFailure.h"
#include "RuntimeResult.h"

#include <cstdint>
#include <memory>

namespace JetEngine::EngineRuntime {

// Coordinates one runtime/game session. The private application host owns this
// object and the referenced graphics device, both on the main thread. The game
// client is created by the project factory and owned until FinalizeShutdown.
class EngineRuntime final {
public:
    EngineRuntime(GraphicsRHI::IGraphicsDevice& graphicsDevice,
                  GameRuntimeClientFactory gameFactory,
                  RuntimeSessionGeneration sessionGeneration,
                  RuntimeFailureInjection failureInjection = RuntimeFailureInjection{});
    ~EngineRuntime();

    EngineRuntime(const EngineRuntime&) = delete;
    EngineRuntime& operator=(const EngineRuntime&) = delete;

    [[nodiscard]] Core::RuntimeResult Initialize(const Application::ApplicationLaunchDesc& launch);
    [[nodiscard]] Core::RuntimeResult LoadRenderSurface(Application::ReloadReason reason,
                                                        GraphicsRHI::RenderSurfaceDesc surface);
    [[nodiscard]] Core::RuntimeResult Tick(double deltaTimeSeconds,
                                           const Application::InputSnapshot& input);
    [[nodiscard]] Core::RuntimeResult RenderFrame();
    [[nodiscard]] Core::RuntimeResult BeginShutdown();
    [[nodiscard]] Core::RuntimeResult UnloadRenderSurface(Application::ReloadReason reason);
    [[nodiscard]] Core::RuntimeResult FinalizeShutdown();

    [[nodiscard]] RuntimeSessionState State() const noexcept;
    [[nodiscard]] RuntimeSessionGeneration SessionGeneration() const noexcept;
    [[nodiscard]] std::uint64_t SurfaceGeneration() const noexcept;
    [[nodiscard]] std::uint64_t GameWorldId() const noexcept;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    [[nodiscard]] const Core::DiagnosticRecorder& Diagnostics() const noexcept;
#endif

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace JetEngine::EngineRuntime
