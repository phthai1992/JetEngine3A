#pragma once

#include "ClassInfo.h"
#include "EntityId.h"
#include "IGameInstance.h"
#include "Object.h"
#include "ObjectId.h"
#include "WorldId.h"

#include <cstdint>

namespace JetEngine::Sandbox {

// The one object this project builds from a type name, exactly as
// configuration will name one when a configuration format exists. It carries a
// tick tally so the demonstration is a real use of a live instance rather than
// a construction that is thrown away -- which is what ADR-0011 asks of the
// consumer that stops this tier landing bare.
//
// Its lifetime is bracketed by the World: built while the World opens,
// released when it closes, and gone from the table after that frame's release
// flush. It owns no entity and interprets nothing about the World; it is a
// demonstration of the object tier, not the start of a gameplay layer.
class SandboxConfiguredObject final : public ObjectRuntime::Object {
    JET_OBJECT_BODY(SandboxConfiguredObject, ObjectRuntime::Object)

public:
    SandboxConfiguredObject() = default;

    void NoteTick() noexcept { ++observedTicks_; }
    [[nodiscard]] std::uint64_t ObservedTicks() const noexcept { return observedTicks_; }

private:
    std::uint64_t observedTicks_ = 0;
};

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

    // The type name this project asks the engine to build, supplied here as a
    // string exactly as a configuration file would later supply it. This
    // feature introduces no configuration format, parser, or schema
    // (research R9).
    static constexpr const char* kConfiguredObjectTypeName = "SandboxConfiguredObject";

    [[nodiscard]] World::WorldId CurrentWorldId() const noexcept { return currentWorldId_; }
    // The object built from kConfiguredObjectTypeName. Invalid before the first
    // World opens and from the moment one closes.
    [[nodiscard]] ObjectRuntime::ObjectId ConfiguredObject() const noexcept {
        return configuredObject_;
    }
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

    // Borrowed for the play session's whole life (OnInit..OnShutdown), which is
    // the term GameInstanceContext already states. It is how this project
    // reaches the engine's one object table and class registry; there is no
    // ambient table to reach instead.
    EngineRuntime::EngineRuntime* engine_ = nullptr;
    ObjectRuntime::ObjectId configuredObject_{};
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
