#pragma once

#include <cstdint>

namespace JetEngine::Application {

struct InputSnapshot;
enum class ReloadReason : std::uint8_t;

} // namespace JetEngine::Application

namespace JetEngine::GraphicsRHI {

struct FrameContext;
struct RenderSurfaceDesc;
class IGraphicsDevice;

} // namespace JetEngine::GraphicsRHI

namespace JetEngine::EngineRuntime {

// RuntimeSession transitions are owned by EngineRuntime and occur only on the
// application main thread. Game clients observe callbacks; they never drive this state.
enum class RuntimeSessionState : std::uint8_t {
    Constructed,
    Initialized,
    Running,
    ShuttingDown,
    Terminated,
};

// A generation identifies one complete game/runtime session. It changes after a
// full host reset, but remains stable across resize and render-target reloads.
using RuntimeSessionGeneration = std::uint64_t;

struct GameStartupContext final {
    RuntimeSessionGeneration sessionGeneration = 0;
    // Borrowed for the client's complete OnStart..OnStop interval. The client may
    // use public RHI contracts but must not destroy or retain the device afterward.
    GraphicsRHI::IGraphicsDevice& graphicsDevice;
};

// Input is immutable and borrowed for this callback only. frameNumber is monotonic
// within one RuntimeSession; deltaTimeSeconds must be finite and non-negative.
struct GameTickContext final {
    std::uint64_t frameNumber;
    double deltaTimeSeconds;
    const Application::InputSnapshot& input;
};

// Both values are borrowed for one callback. A client must release resources for
// the described surface before the corresponding unloading callback returns.
struct GameRenderSurfaceContext final {
    Application::ReloadReason reason;
    const GraphicsRHI::RenderSurfaceDesc& surface;
};

// The frame and its command list/target handles are valid only until this callback
// returns. A client must not retain any address or handle borrowed through it.
struct GameRenderContext final {
    GraphicsRHI::FrameContext& frame;
};

} // namespace JetEngine::EngineRuntime
