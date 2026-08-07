#pragma once

#include "RuntimeResult.h"
#include "WorldId.h"

#include <cstdint>
#include <unordered_set>

namespace JetEngine::Application {
struct FrameTime;
} // namespace JetEngine::Application

namespace JetEngine::EngineRuntime {
class WorldContext;
} // namespace JetEngine::EngineRuntime

namespace JetEngine::World {

// A World never returns to an earlier phase. Reopening produces a new World with
// a new identity and a new generation.
enum class WorldPhase : std::uint8_t {
    Created,    // storage exists; the play session may populate it
    Playing,    // BeginPlay dispatched; ticking
    EndingPlay, // EndPlay dispatched; no new objects, no ticking
    Destroyed,
};

// Engine-owned object. Created and destroyed only by WorldContext, only in the
// engine's transition frame phase. Owns identity, lifecycle phase, accumulated
// time, object storage, and the deferred-release queue. Owns no game mode,
// controller, pawn, camera, or other gameplay rule -- those stay in Framework.
class World final {
public:
    World(WorldId id, WorldGeneration generation) noexcept;

    [[nodiscard]] WorldId Id() const noexcept { return id_; }
    [[nodiscard]] WorldGeneration Generation() const noexcept { return generation_; }
    [[nodiscard]] WorldPhase Phase() const noexcept { return phase_; }
    [[nodiscard]] double TimeSeconds() const noexcept { return timeSeconds_; }

    // Test-only production seam. The object model (ADR-0008) has no producer
    // yet; a synthetic non-zero token exercises the deferred-release safe point
    // before one exists. A request never takes effect immediately -- only the
    // next FlushPendingRelease call applies it. Requesting the same token more
    // than once before it is flushed is a safe no-op.
    using ReleaseToken = std::uint64_t;
    void RequestRelease(ReleaseToken token);
    [[nodiscard]] bool WasReleased(ReleaseToken token) const noexcept;
    [[nodiscard]] std::size_t PendingReleaseCount() const noexcept;

private:
    friend class EngineRuntime::WorldContext;
    // Test-only access point to the engine-only lifecycle operations below,
    // used exclusively by World/Tests/WorldLifetimeTests.cpp. Production code
    // must go through WorldContext.
    friend struct WorldTestAccess;

    [[nodiscard]] Core::RuntimeResult BeginPlay();
    void Tick(const Application::FrameTime& time);
    void FlushPendingRelease();
    void EndPlay() noexcept;

    WorldId id_;
    WorldGeneration generation_;
    WorldPhase phase_ = WorldPhase::Created;
    double timeSeconds_ = 0.0;
    std::unordered_set<ReleaseToken> pendingRelease_;
    std::unordered_set<ReleaseToken> released_;
};

} // namespace JetEngine::World
