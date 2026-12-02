#include "SubsystemRegistry.h"

#include <utility>

namespace JetEngine::EngineRuntime {

SubsystemRegistry::~SubsystemRegistry() {
    ShutdownAllReverse();
}

Core::RuntimeResult SubsystemRegistry::Register(std::unique_ptr<IEngineSubsystem> subsystem,
                                                SubsystemSlotId* outSlot) {
    if (outSlot != nullptr) {
        *outSlot = kInvalidSubsystemSlot;
    }
    if (initialized_) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "Engine.Subsystem.Register",
                                            "Cannot register subsystem after InitializeAll.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    if (!subsystem) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Engine.Subsystem.Register",
                                            "Subsystem pointer must not be null.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    if (count_ >= kMaxEngineSubsystems) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded,
                                            "Engine.Subsystem.Register",
                                            "SubsystemRegistry capacity exceeded.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }

    const SubsystemSlotId slot = count_;
    phaseMasks_[slot] = subsystem->PhaseMask();
    slots_[slot] = std::move(subsystem);
    ++count_;
    if (outSlot != nullptr) {
        *outSlot = slot;
    }
    return Core::RuntimeResult::Success();
}

SubsystemSlotId SubsystemRegistry::FindSlot(std::string_view name) const noexcept {
    if (name.empty()) {
        return kInvalidSubsystemSlot;
    }
    for (std::uint32_t i = 0; i < count_; ++i) {
        const char* subName = slots_[i] ? slots_[i]->Name() : nullptr;
        if (subName != nullptr && name == subName) {
            return i;
        }
    }
    return kInvalidSubsystemSlot;
}

Core::RuntimeResult SubsystemRegistry::InitializeAll(const SubsystemInitContext& ctx) {
    if (initialized_) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "Engine.Subsystem.Init",
                                            "SubsystemRegistry is already initialized.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }

    initializedCount_ = 0;
    for (std::uint32_t i = 0; i < count_; ++i) {
        Core::RuntimeResult result = slots_[i]->Initialize(ctx);
        if (!result) {
            for (std::uint32_t j = i; j > 0; --j) {
                slots_[j - 1]->Shutdown();
            }
            initializedCount_ = 0;
            initialized_ = false;
            return result;
        }
        phaseMasks_[i] = slots_[i]->PhaseMask();
        initializedCount_ = i + 1;
    }

    initialized_ = true;
    return Core::RuntimeResult::Success();
}

void SubsystemRegistry::ShutdownAllReverse() noexcept {
    for (std::uint32_t i = initializedCount_; i > 0; --i) {
        slots_[i - 1]->Shutdown();
    }
    initializedCount_ = 0;
    initialized_ = false;
}

void SubsystemRegistry::NotifyWorldOpened(World::World& world) noexcept {
    if (!initialized_) {
        return;
    }
    for (std::uint32_t i = 0; i < initializedCount_; ++i) {
        slots_[i]->OnWorldOpened(world);
    }
}

void SubsystemRegistry::NotifyWorldClosing(World::World& world) noexcept {
    if (!initialized_) {
        return;
    }
    for (std::uint32_t i = initializedCount_; i > 0; --i) {
        slots_[i - 1]->OnWorldClosing(world);
    }
}

Core::RuntimeResult SubsystemRegistry::DispatchPhase(FramePhase phase, SubsystemFrameContext& ctx) {
    if (!initialized_ || initializedCount_ == 0) {
        return Core::RuntimeResult::Success();
    }
    ctx.phase = phase;
    ctx.subsystems = this;
    const FramePhaseMask bit = FramePhaseBit(phase);
    for (std::uint32_t i = 0; i < initializedCount_; ++i) {
        if ((phaseMasks_[i] & bit) == 0) {
            continue;
        }
        Core::RuntimeResult result = slots_[i]->OnPhase(phase, ctx);
        if (!result) {
            return result;
        }
    }
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::EngineRuntime
