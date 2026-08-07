#pragma once

#include "RuntimeLifecycleTypes.h"
#include "RuntimeResult.h"
#include "WorldDesc.h"

#include <cstdint>

namespace JetEngine::Application {
struct FrameTime;
struct InputSnapshot;
} // namespace JetEngine::Application

namespace JetEngine::World {
class World;
} // namespace JetEngine::World

namespace JetEngine::GraphicsRHI {
class IGraphicsDevice;
} // namespace JetEngine::GraphicsRHI

namespace JetEngine::EngineRuntime {

class EngineRuntime;

// Borrowed for the play session's whole life (OnInit..OnShutdown); must not be
// destroyed or retained beyond it. `engine` exists so a game can request a
// World transition (EngineRuntime::RequestOpenWorld) from inside its own
// callbacks. `graphicsDevice` is TEMPORARY -- see IGameInstance below.
struct GameInstanceContext final {
    RuntimeSessionGeneration sessionGeneration = 0;
    EngineRuntime& engine;
    GraphicsRHI::IGraphicsDevice& graphicsDevice;
};

// Borrowed for one OnTick callback only.
struct GameUpdateContext final {
    const Application::FrameTime& time;
    const Application::InputSnapshot& input;
};

// The single seat a game project implements: the play session. It brackets
// every World the game opens and is the only place where state that must
// survive a World change may be stored. A game must not create, destroy, or
// sequence a World itself, and must not assume a World exists at any given
// moment -- CurrentWorld() may be null.
//
// TEMPORARY: OnRenderSurfaceLoaded, OnRenderFrame, and OnRenderSurfaceUnloading,
// and the graphics device in GameInstanceContext, are removed from this
// contract once a Renderer module exists (roadmap 003.21-003.22); until then
// the sample content is drawn through this seam. See EngineRuntime/README.md.
class IGameInstance {
public:
    virtual ~IGameInstance() = default;

    IGameInstance(const IGameInstance&) = delete;
    IGameInstance& operator=(const IGameInstance&) = delete;
    IGameInstance(IGameInstance&&) = delete;
    IGameInstance& operator=(IGameInstance&&) = delete;

    // Once, after required engine services are available and before any World
    // exists. A failure prevents World opening and is followed by reverse-order
    // cleanup of completed stages.
    [[nodiscard]] virtual Core::RuntimeResult OnInit(const GameInstanceContext& context) = 0;

    // Once, immediately after OnInit. Returns the descriptor of the first
    // World to open. An unusable descriptor is a named startup failure.
    [[nodiscard]] virtual World::WorldDesc StartupWorld() const = 0;

    // Once per World, while it is in phase Created. Everything the World needs
    // at open must exist before begin-play; nothing is populated after
    // begin-play as part of World opening. `world` is borrowed for this
    // callback only.
    [[nodiscard]] virtual Core::RuntimeResult OnWorldOpening(World::World& world,
                                                             const World::WorldDesc& desc) = 0;

    // Once per World, after end-play and before destruction. Must be
    // idempotent and safe after a partial open. `world` is borrowed for this
    // callback only.
    virtual void OnWorldClosing(World::World& world) noexcept = 0;

    // Optional game-global update, after the World tick. Runs even when no
    // World is playing. The default implementation does nothing.
    [[nodiscard]] virtual Core::RuntimeResult OnTick(const GameUpdateContext&) {
        return Core::RuntimeResult::Success();
    }

    // Once, during final teardown, after the last World is destroyed. Must be
    // idempotent.
    virtual void OnShutdown() noexcept = 0;

    // TEMPORARY graphics members. See the class comment above.
    [[nodiscard]] virtual Core::RuntimeResult OnRenderSurfaceLoaded(
        const GameRenderSurfaceContext& context) = 0;
    [[nodiscard]] virtual Core::RuntimeResult OnRenderFrame(GameRenderContext& context) = 0;
    virtual void OnRenderSurfaceUnloading(const GameRenderSurfaceContext& context) noexcept = 0;

protected:
    IGameInstance() = default;
};

using GameInstancePtr = Core::Owned<IGameInstance>;
using GameInstanceFactory = GameInstancePtr (*)();

} // namespace JetEngine::EngineRuntime
