#pragma once
#include "ProjectContent.h"
#include "InputEvents.h"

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

    void NoteTick() noexcept {
        ++observedTicks_;
    }
    [[nodiscard]] std::uint64_t ObservedTicks() const noexcept {
        return observedTicks_;
    }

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
    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc& desc,
                                       Asset::AssetAccess worldAssets) override;
    EngineRuntime::GameCleanupResult
    OnWorldClosing(World::World& world, ObjectRuntime::ObjectCloseAccess closeAccess,
                   EngineRuntime::WorldCloseReason reason) override;
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& context) override;
    EngineRuntime::GameCleanupResult OnShutdown() override;
    [[nodiscard]] EngineRuntime::ViewpointDesc CurrentViewpoint() const override;

    // The type name this project asks the engine to build, supplied here as a
    // string exactly as a configuration file would later supply it. This
    // feature introduces no configuration format, parser, or schema
    // (research R9).
    static constexpr const char* kConfiguredObjectTypeName = "SandboxConfiguredObject";

    [[nodiscard]] World::WorldId CurrentWorldId() const noexcept {
        return currentWorldId_;
    }
    // The object built from kConfiguredObjectTypeName. Invalid before the first
    // World opens and from the moment one closes.
    [[nodiscard]] ObjectRuntime::ObjectId ConfiguredObject() const noexcept {
        return configuredObject_;
    }
    [[nodiscard]] bool IsWorldPlaying() const noexcept {
        return worldPlaying_;
    }
    // The marker entity this instance populates into every World it opens.
    // Invalid before the first World opens and after it closes.
    [[nodiscard]] World::EntityId MarkerEntity() const noexcept {
        return markerEntity_;
    }

    // The accumulated viewpoint steering. Reported so the input path can be
    // measured without a window: what a player does is only observable through
    // what the game did with it.
    //
    // Yaw is positive turning right, pitch is positive looking up, and the
    // position is in world units. All three are reset when a World closes,
    // because the next World issues a new viewpoint entity at its own authored
    // placement.
    [[nodiscard]] float ViewYawRadians() const noexcept {
        return viewYawRadians_;
    }
    [[nodiscard]] float ViewPitchRadians() const noexcept {
        return viewPitchRadians_;
    }
    [[nodiscard]] float ViewPositionX() const noexcept {
        return viewPositionX_;
    }
    [[nodiscard]] float ViewPositionY() const noexcept {
        return viewPositionY_;
    }
    [[nodiscard]] float ViewPositionZ() const noexcept {
        return viewPositionZ_;
    }

    // How many times this instance has written the viewpoint entity's
    // transform since the World opened.
    //
    // This exists to make FR-026 measurable rather than argued. "The transform
    // ends up unchanged" is not the property US6 needs -- a write dirties the
    // entity's subtree and re-enters the settle path, which is exactly the
    // machinery four features' gates measure. The property is that a frame
    // with no input performs **no write at all**, and a counter is the only
    // way a test can see that (research R11).
    [[nodiscard]] std::uint64_t ViewpointWriteCount() const noexcept {
        return viewpointWriteCount_;
    }

private:
    // Turns one frame's snapshot into accumulated steering and, only when that
    // frame's accumulated change is non-zero, one transform write. `world` is
    // borrowed for the call.
    void SteerViewpoint(World::World& world, const Application::InputSnapshot& input,
                        float deltaSeconds);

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
    const Asset::ProjectContentDesc* startupContent_ = nullptr;
    Asset::AssetAccess assets_{};
    std::array<Asset::AssetDemand, 3> contentDemands_{};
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
    // The accumulated look and position the viewpoint entity is placed from
    // (data-model section 5). Plain floats, not math value types: this is a
    // public header, and none of the three needs to be anything more.
    //
    // What an input *means* is decided here and nowhere else. The engine
    // delivers the sample and interprets none of it -- there is no action,
    // binding, mapping, or sensitivity mechanism anywhere below this class,
    // and there is no platform branch in it either (FR-025, contract C14).
    float viewYawRadians_ = 0.0F;
    Application::InputContactId lookContact_{};
    float viewPitchRadians_ = 0.0F;
    float viewPositionX_ = 0.0F;
    float viewPositionY_ = 0.0F;
    float viewPositionZ_ = 0.0F;
    std::uint64_t viewpointWriteCount_ = 0;
    bool worldPlaying_ = false;
};

[[nodiscard]] EngineRuntime::GameInstancePtr CreateSandboxGameInstance();

} // namespace JetEngine::Sandbox
