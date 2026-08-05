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
CreateForgeGraphicsDevice();

// The private Launcher host copies a borrowed platform-window value immediately
// before surface load and clears it only after every dependent resource unloads.
// No foundation, Win32, Android, or Vulkan declaration crosses this boundary.
[[nodiscard]] Core::RuntimeResult
BindForgeApplicationWindow(GraphicsRHI::IGraphicsDevice& device,
                           std::uintptr_t applicationWindow);

[[nodiscard]] Core::RuntimeResult
ClearForgeApplicationWindow(GraphicsRHI::IGraphicsDevice& device);

#if JETENGINE_ENABLE_AUTOMATION
// Automation-only host control implemented without exposing foundation screenshot types.
[[nodiscard]] bool RequestForgeScreenshot(GraphicsRHI::IGraphicsDevice& device,
                                          const std::string& captureName);
#endif

} // namespace JetEngine::ForgeBackend
