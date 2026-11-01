#pragma once

#include "BuildConfig.h"
#include "IGraphicsDevice.h"
#include "RuntimeResult.h"

#include <cstdint>
#include <memory>
#if JETENGINE_ENABLE_AUTOMATION
#include <string>
#endif

namespace JetEngine::ForgeBackend {

// Device/renderer initialization is independent of a presentation window. The
// returned device owns all backend state and starts with no native window bound.
[[nodiscard]] std::unique_ptr<GraphicsRHI::IGraphicsDevice>
CreateForgeGraphicsDevice(std::uint64_t deviceEpoch);

// The private Launcher host copies a borrowed platform-window value immediately
// before surface load and clears it only after every dependent resource unloads.
// No foundation, Win32, Android, or Vulkan declaration crosses this boundary.
[[nodiscard]] Core::RuntimeResult
BindForgeApplicationWindow(GraphicsRHI::IGraphicsDevice& device,
                           std::uintptr_t applicationWindow);

[[nodiscard]] Core::RuntimeResult
ClearForgeApplicationWindow(GraphicsRHI::IGraphicsDevice& device);

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
// Explicit development validation only, owner thread with a loaded surface.
// The native gate is always signaled before presentation/cleanup; no native
// pointer escapes, and the returned witness is written only on full success.
struct ForgeLifetimeProbeResult final {
    std::uint64_t deviceEpoch=0,allocationBytes=0,submittedSerial=0,completedSerial=0;
    bool nativeFencePending=false,retainedUntilFence=false,discardResolved=false;
};
[[nodiscard]] Core::RuntimeResult ValidateForgeResourceLifetime(GraphicsRHI::IGraphicsDevice&,ForgeLifetimeProbeResult&);
struct ForgeUploadProbeResult final {
    std::uint64_t deviceEpoch=0,bufferBytes=0,peakFrameBytes=0,frameAllowance=0;
    std::uint32_t frames=0;
    bool partialPending=false,finalResident=false;
};
[[nodiscard]] Core::RuntimeResult ValidateForgeUploads(GraphicsRHI::IGraphicsDevice&,ForgeUploadProbeResult&);
#endif

#if JETENGINE_ENABLE_AUTOMATION
// Automation-only host control implemented without exposing foundation screenshot types.
[[nodiscard]] bool RequestForgeScreenshot(GraphicsRHI::IGraphicsDevice& device,
                                          const std::string& captureName);
#endif

} // namespace JetEngine::ForgeBackend
