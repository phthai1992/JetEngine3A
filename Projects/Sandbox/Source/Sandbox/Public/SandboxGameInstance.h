#pragma once

#include "EntityId.h"
#include "IGameInstance.h"
#include "WorldId.h"

#include <cstdint>

namespace JetEngine::Sandbox {

// Project-owned play session. It consumes public Engine contracts only and
// exposes no graphics device, frame, or presentation-surface type -- drawing
// is an engine concern (Renderer::SceneRenderer). The game contributes only
// game rules: which entities are drawable, and which entity the world is
// seen through. World population is described here, but the World itself is
// created and destroyed only by the engine.
class SandboxGameInstance final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& context) override;
    [[nodiscard]] World::WorldDesc StartupWorld() const override;
    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc& desc) override;
    void OnWorldClosing(World::World& world) noexcept override;
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& context) override;
    void OnShutdown() noexcept override;
    [[nodiscard]] EngineRuntime::ViewpointDesc CurrentViewpoint() const override;

    [[nodiscard]] World::WorldId CurrentWorldId() const noexcept { return currentWorldId_; }
    [[nodiscard]] bool IsWorldPlaying() const noexcept { return worldPlaying_; }
    // The marker entity this instance populates into every World it opens.
    // Invalid before the first World opens and after it closes.
    [[nodiscard]] World::EntityId MarkerEntity() const noexcept { return markerEntity_; }

private:
    // Emits the marker entity's identity, liveness, and placement on the
    // engine's diagnostic channel. Emitted from here rather than sampled by
    // the host: the host cannot see a Sandbox-owned EntityId, so only this
    // class can report what survived a surface replacement. Both arguments
    // are borrowed for the call only.
    void RecordMarker(World::World& world, EngineRuntime::IGameDiagnosticSink& diagnostics) const;

    World::WorldId currentWorldId_{0};
    World::EntityId markerEntity_{};
    // The two drawable sample entities and the entity the world is seen
    // through. All three are dropped with the World that issued them, like
    // the marker.
    World::EntityId firstDrawable_{};
    World::EntityId secondDrawable_{};
    World::EntityId viewpointEntity_{};
    // Ticks between marker emissions. A surface teardown/recreate cycle in the
    // integration scripts spans far more ticks than this, so every cycle is
    // bracketed by markers, while the trace stays a few dozen events rather
    // than one per frame.
    static constexpr std::uint64_t kMarkerTickInterval = 30;
    bool worldPlaying_ = false;
};

[[nodiscard]] EngineRuntime::GameInstancePtr CreateSandboxGameInstance();

} // namespace JetEngine::Sandbox
