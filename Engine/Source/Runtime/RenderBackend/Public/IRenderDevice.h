#pragma once

#include "RenderBackendTypes.h"
#include "RuntimeResult.h"

#include <cstdint>

namespace JetEngine::RenderBackend {

// Narrow ISP interface for device and presentation-surface lifecycle.
// Owner-thread-only. AttachNativeSurface accepts an opaque integer handle
// supplied solely by Launcher from Platform::IPlatformWindow::NativeWindowHandle().
class IRenderDevice {
public:
    virtual ~IRenderDevice() = default;

    virtual Core::RuntimeResult Initialize() = 0;
    virtual Core::RuntimeResult WaitIdle() = 0;
    virtual void Shutdown() noexcept = 0;

    [[nodiscard]] virtual std::uint64_t DeviceEpoch() const noexcept = 0;
    [[nodiscard]] virtual DeviceHealth Health() const noexcept = 0;

    virtual Core::RuntimeResult AttachNativeSurface(std::uintptr_t nativeWindowHandle) = 0;
    virtual void DetachNativeSurface() noexcept = 0;

    // In/out: caller supplies extent and generation; backend supplies colorFormat
    // and imageCount. A zero-sized extent is not loadable and must be skipped.
    virtual Core::RuntimeResult LoadRenderSurface(RenderSurfaceDesc& surface) = 0;
    virtual void UnloadRenderSurface(std::uint64_t surfaceGeneration) noexcept = 0;

protected:
    IRenderDevice() = default;
    IRenderDevice(const IRenderDevice&) = default;
    IRenderDevice& operator=(const IRenderDevice&) = default;
};

} // namespace JetEngine::RenderBackend
