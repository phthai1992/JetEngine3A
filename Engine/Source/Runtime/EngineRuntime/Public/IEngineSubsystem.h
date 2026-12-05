#pragma once
// @je-contract: Docs/Architecture/Contracts/gameplay-lifecycle.md | @je-adr: 0024, 0036, 0040

#include "FramePhase.h"
#include "RuntimeLifecycleTypes.h"
#include "RuntimeResult.h"

#include <cstdint>

namespace JetEngine::Application {
struct FrameTime;
struct InputSnapshot;
} // namespace JetEngine::Application

namespace JetEngine::World {
class World;
} // namespace JetEngine::World

namespace JetEngine::EngineRuntime {

class EngineRuntime;
class SubsystemRegistry;

using SubsystemSlotId = std::uint32_t;
inline constexpr SubsystemSlotId kInvalidSubsystemSlot = ~SubsystemSlotId{0};
inline constexpr std::uint32_t kMaxEngineSubsystems = 16;

using FramePhaseMask = std::uint32_t;

[[nodiscard]] constexpr FramePhaseMask FramePhaseBit(FramePhase phase) noexcept {
    return FramePhaseMask{1u} << static_cast<std::uint8_t>(phase);
}

inline constexpr FramePhaseMask kFramePhaseMaskNone = 0u;
inline constexpr FramePhaseMask kFramePhaseMaskAll =
    FramePhaseBit(FramePhase::BeginFrame) | FramePhaseBit(FramePhase::Input) |
    FramePhaseBit(FramePhase::WorldTransition) | FramePhaseBit(FramePhase::Tick) |
    FramePhaseBit(FramePhase::DeferredRelease) | FramePhaseBit(FramePhase::Extract) |
    FramePhaseBit(FramePhase::Render) | FramePhaseBit(FramePhase::Present) |
    FramePhaseBit(FramePhase::EndFrame);

// Borrowed during IEngineSubsystem::Initialize only. Must not be retained.
struct SubsystemInitContext final {
    RuntimeSessionGeneration sessionGeneration = 0;
    EngineRuntime& engine;
    const SubsystemRegistry& subsystems;
};

// Borrowed during IEngineSubsystem::OnPhase only. Zero heap allocation.
struct SubsystemFrameContext final {
    FramePhase phase = FramePhase::BeginFrame;
    const Application::FrameTime* time = nullptr;
    const Application::InputSnapshot* input = nullptr;
    World::World* world = nullptr;
    const SubsystemRegistry* subsystems = nullptr;
};

// Narrow pluggable runtime subsystem contract (ADR-0036).
// Subsystems declare explicit PhaseMask() membership and register in dependency
// order at the Composition Root (Launcher) before EngineRuntime::Initialize.
class IEngineSubsystem {
public:
    virtual ~IEngineSubsystem() = default;

    IEngineSubsystem(const IEngineSubsystem&) = delete;
    IEngineSubsystem& operator=(const IEngineSubsystem&) = delete;
    IEngineSubsystem(IEngineSubsystem&&) = delete;
    IEngineSubsystem& operator=(IEngineSubsystem&&) = delete;

    [[nodiscard]] virtual const char* Name() const noexcept = 0;

    [[nodiscard]] virtual FramePhaseMask PhaseMask() const noexcept {
        return kFramePhaseMaskNone;
    }

    [[nodiscard]] virtual Core::RuntimeResult Initialize(const SubsystemInitContext&) {
        return Core::RuntimeResult::Success();
    }

    virtual void Shutdown() noexcept {
    }

    virtual void OnWorldOpened(World::World&) noexcept {
    }

    virtual void OnWorldClosing(World::World&) noexcept {
    }

    [[nodiscard]] virtual Core::RuntimeResult OnPhase(FramePhase, SubsystemFrameContext&) {
        return Core::RuntimeResult::Success();
    }

protected:
    IEngineSubsystem() = default;
};

} // namespace JetEngine::EngineRuntime
