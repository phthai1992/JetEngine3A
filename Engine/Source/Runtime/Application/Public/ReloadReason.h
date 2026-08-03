#pragma once

#include <cstdint>

namespace JetEngine::Application {

/// Explains why render-surface-dependent state is being created or removed.
///
/// This engine-owned value is copied at each main-thread load/unload callback.
/// Resize and RenderTargetChange preserve the runtime session and game World;
/// Shutdown participates in full ordered teardown. A foundation device reset is
/// intentionally not public: the old session observes Shutdown and the host then
/// creates a new session through its full reinitialization lifecycle.
enum class ReloadReason : std::uint8_t {
    InitialLoad,
    Resize,
    RenderTargetChange,
    Shutdown
};

} // namespace JetEngine::Application
