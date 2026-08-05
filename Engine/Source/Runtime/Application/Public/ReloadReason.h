#pragma once

#include <cstdint>

namespace JetEngine::Application {

/// Explains why render-surface-dependent state is being created or removed.
///
/// This engine-owned value is copied at each main-thread load/unload callback.
/// Resize, RenderTargetChange, and SurfaceRecreated preserve the runtime session
/// and game World. SurfaceRecreated replaces every window-dependent presentation
/// resource while the initialized session remains alive. Shutdown participates in
/// full ordered teardown. Platform hosts privately classify their native events;
/// no foundation or native-window type crosses this contract.
enum class ReloadReason : std::uint8_t {
    InitialLoad,
    Resize,
    RenderTargetChange,
    SurfaceRecreated,
    Shutdown
};

} // namespace JetEngine::Application
