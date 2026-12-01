#pragma once
#include "IComponentDomain.h"
#include "PlayComponentTypes.h"
#include "EntityId.h"
#include <limits>

namespace JetEngine::GameFramework::Detail {
enum class ComponentPhase : std::uint8_t { Pending, Prepared, Ready, Ending, Retiring };
constexpr PlayReferenceState PublicComponentPhase(ComponentPhase phase) noexcept {
    return phase == ComponentPhase::Ready ? PlayReferenceState::Ready
           : phase == ComponentPhase::Ending || phase == ComponentPhase::Retiring
               ? PlayReferenceState::Ending
               : PlayReferenceState::Pending;
}
enum ComponentFlags : std::uint16_t {
    ComponentOccupied = 1,
    ComponentRoot = 2,
    ComponentPrepareEntered = 4,
    ComponentStartAttempted = 8,
    ComponentStarted = 16,
    ComponentStopAttempted = 32,
    ComponentReleaseAttempted = 64,
    ComponentUpdate = 128,
    ComponentDesiredUpdate = 256,
    ComponentCommandQueued = 512,
    ComponentPendingPreparation = 1024,
    ComponentNativeReleaseReady = 2048
};
// No per-member strings/FailureSummary, transform clone, map or arena slot.
// Owner index+generation must match the live owner before dereferencing it.
struct ComponentRecord final {
    ObjectRuntime::ObjectId id{};
    PlayComponent* object = nullptr;
    const ObjectRuntime::ClassInfo* type = nullptr;
    std::uint64_t sequence = 0, due = 0;
    World::EntityId entity{};
    std::uint32_t owner = UINT32_MAX, ownerGeneration = 0, nextOwner = UINT32_MAX, bytes = 0;
    ComponentKey key{};
    Core::RuntimeResultCode failureCode = Core::RuntimeResultCode::Success;
    std::uint16_t flags = 0;
    ComponentPhase phase = ComponentPhase::Pending;
    PlayEndReason reason = PlayEndReason::None;
    ComponentFailureStage failureStage = ComponentFailureStage::None;
    ComponentDomainSlot domainSlot = kInvalidComponentDomainSlot;
};
// Target owner is necessarily the source's exact qualified owner. Store the
// parent's complete ObjectId; revalidate it and the owner at apply, never a pointer.
struct SceneMutationRecord final {
    ObjectRuntime::ObjectId parent{};
    std::uint64_t sequence = 0;
    Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
    ComponentOperationState state = ComponentOperationState::Cancelled;
    SceneAttachmentRule rule = SceneAttachmentRule::KeepLocal;
    bool retained = false;
};
struct ComponentOwnerLinks final {
    std::uint32_t first = UINT32_MAX, last = UINT32_MAX, count = 0;
};
struct ComponentCohort final {
    std::uint64_t sequence = 0, boundary = 0;
    std::uint32_t count = 0;
};
static_assert(sizeof(ComponentRecord) <= 160, "ADR-0027 compact component layout gate.");
static_assert(sizeof(SceneMutationRecord) <= 64, "ADR-0027 bounded topology layout gate.");

// Requested bytes, including array alignment; excludes allocator bookkeeping.
// Saturation is an explicit rejected layout, never an accidentally small sum.
class MetadataLayout final {
public:
    void Add(std::size_t count, std::size_t size, std::size_t alignment) noexcept {
        constexpr auto max = std::numeric_limits<std::size_t>::max();
        if (!count || !size)
            return;
        if (bytes_ == max || !alignment || count > max / size) {
            bytes_ = max;
            return;
        }
        const auto pad = (alignment - bytes_ % alignment) % alignment;
        const auto amount = count * size;
        if (pad > max - bytes_ || amount > max - bytes_ - pad) {
            bytes_ = max;
            return;
        }
        bytes_ += pad + amount;
    }
    template <class T> void Array(std::size_t count) noexcept {
        if (count)
            Add(count, sizeof(T), alignof(T));
    }
    std::size_t Bytes() const noexcept {
        return bytes_;
    }

private:
    std::size_t bytes_ = 0;
};
bool TakeSequence(std::uint64_t& next, std::uint64_t ceiling, std::uint64_t& out) noexcept;
bool AdvanceBoundary(std::uint64_t& boundary, std::uint64_t ceiling) noexcept;
bool TerminalInvocationReserve(std::uint64_t objects, std::uint64_t components,
                               std::uint64_t levels, std::uint64_t& out) noexcept;

// One World-owned set of fixed arrays. Native payloads share world.nativeBytes_;
// commands and creation/boundary counters belong to PlayWorldState, not this pool.
class PlayComponentState final {
    friend class PlayWorldState;
    friend class PlayComponentDispatcher;
    friend class StaticMeshDomain;

public:
    explicit PlayComponentState(const PlayLimits&);
    static void Account(MetadataLayout&, const PlayLimits&) noexcept;
    ComponentRecord* At(std::uint32_t i) noexcept {
        return i < capacity_ ? &records_[i] : nullptr;
    }
    const ComponentRecord* At(std::uint32_t i) const noexcept {
        return i < capacity_ ? &records_[i] : nullptr;
    }
    ComponentOwnerLinks* Owner(std::uint32_t i) noexcept {
        return i < ownerCapacity_ ? &owners_[i] : nullptr;
    }
    const ComponentOwnerLinks* Owner(std::uint32_t i) const noexcept {
        return i < ownerCapacity_ ? &owners_[i] : nullptr;
    }
    bool KeyReserved(std::uint32_t owner, std::uint32_t generation,
                     const ComponentKey&) const noexcept;
    void Freeze(std::uint64_t sequence, std::uint64_t boundary) noexcept {
        cohort_ = {sequence, boundary, orderCount_};
    }
    const ComponentCohort& Cohort() const noexcept {
        return cohort_;
    }
    std::uint32_t Count() const noexcept {
        return orderCount_;
    }

private:
    Core::Owned<ComponentRecord[]> records_;
    Core::Owned<SceneMutationRecord[]> mutations_;
    Core::Owned<std::uint32_t[]> order_;
    Core::Owned<ComponentOwnerLinks[]> owners_;
    std::uint32_t capacity_ = 0, ownerCapacity_ = 0, orderCount_ = 0;
    ComponentCohort cohort_{};
};
}
