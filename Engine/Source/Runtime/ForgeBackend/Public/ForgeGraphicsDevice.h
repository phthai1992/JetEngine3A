#pragma once

#include "BuildConfig.h"
#include "IGraphicsDevice.h"

#include <cstdint>
#include <memory>
#if JETENGINE_ENABLE_AUTOMATION
#include <string>
#endif

namespace JetEngine::ForgeBackend {

// Accepts the copied numeric value of the Win32 window handle. No foundation
// declaration crosses this public boundary. The returned device owns all backend state.
[[nodiscard]] std::unique_ptr<GraphicsRHI::IGraphicsDevice>
CreateForgeGraphicsDevice(std::uintptr_t applicationWindow);

#if JETENGINE_ENABLE_AUTOMATION
// Automation-only host control implemented without exposing foundation screenshot types.
[[nodiscard]] bool RequestForgeScreenshot(GraphicsRHI::IGraphicsDevice& device,
                                          const std::string& captureName);
#endif

} // namespace JetEngine::ForgeBackend
