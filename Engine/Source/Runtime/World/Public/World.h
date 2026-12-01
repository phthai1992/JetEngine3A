#pragma once
#include "IWorldStorage.h"

#include "EntityId.h"
#include "LevelDesc.h"
#include "EntityTransform.h"
#include "RuntimeResult.h"
#include "WorldId.h"

#include <cstddef>
#include <cstdint>
#include <vector>
#include <memory>
#include <array>

namespace JetEngine::Application {
struct FrameTime;
} // namespace JetEngine::Application

namespace JetEngine::EngineRuntime {
class WorldContext;
} // namespace JetEngine::EngineRuntime

namespace JetEngine::RenderCore {
class RenderSceneBuilder;
} // namespace JetEngine::RenderCore

namespace JetEngine::World {

// A World never returns to an earlier phase. Reopening produces a new World with
// a new identity and a new generation.
enum class WorldPhase : std::uint8_t {
    Created,    // storage exists; the play session may populate it
    Playing,    // BeginPlay dispatched; ticking
    EndingPlay, // EndPlay dispatched; no new objects, no ticking
    Destroyed,
};

// Technical placement policy; ownership and gameplay attachment stay above World.
enum class ReparentRule : std::uint8_t { KeepLocal, KeepWorld };

// Engine-owned object. Created and destroyed only by WorldContext, only in the
// engine's transition frame phase. Owns identity, lifecycle phase, accumulated
// time, object storage, and the deferred-release queue. Owns no game mode,
// controller, pawn, camera, or other gameplay rule -- those stay in Framework.
class World final {
public:
    World(WorldId id, WorldGeneration generation) noexcept;
    ~World() noexcept;
    World(const World&) = delete;
    World& operator=(const World&) = delete;
    // ADR0021: move-only captured placement data; no reference to the live World.
    class SettlementWork final {
    public:
        SettlementWork();
        ~SettlementWork();
        SettlementWork(SettlementWork&&) noexcept;
        SettlementWork& operator=(SettlementWork&&) noexcept;
        struct MemoryRange {
            std::uintptr_t begin = 0;
            std::size_t size = 0;
            bool write = false;
        };
        std::array<MemoryRange, 8> Access() const noexcept;
        SettlementWork(const SettlementWork&) = delete;
        SettlementWork& operator=(const SettlementWork&) = delete;

    private:
        friend class World;
        struct Data;
        std::unique_ptr<Data> data_;
    };
    Core::RuntimeResult CaptureSettlement(SettlementWork&);
    static void Prepare(SettlementWork&);
    Core::RuntimeResult ApplySettlement(SettlementWork&);

    [[nodiscard]] WorldId Id() const noexcept {
        return id_;
    }
    [[nodiscard]] WorldGeneration Generation() const noexcept {
        return generation_;
    }
    [[nodiscard]] WorldPhase Phase() const noexcept {
        return phase_;
    }
    [[nodiscard]] double TimeSeconds() const noexcept {
        return timeSeconds_;
    }

    // Entity lifetime -----------------------------------------------------
    // Creation is accepted while the World is open for population (Created) or
    // playing; it is rejected with the invalid identity once the World is
    // ending play or destroyed, giving the "no new objects while ending play"
    // rule its first enforcement point.
    [[nodiscard]] EntityId CreateEntity();
    [[nodiscard]] EntityId CreateEntity(LevelId);
    // Owner-thread intent. Applied by WorldTransition after author calls unwind.
    Core::RuntimeResult QueueLevelVisible(LevelId, bool);
    LevelId PersistentLevel() const noexcept {
        return {id_, generation_, 0, 1};
    }
    LevelId EntityLevel(EntityId) const noexcept;
    bool IsLevelAlive(LevelId) const noexcept;
    bool IsLevelPublished(LevelId) const noexcept;
    bool IsLevelOpen(LevelId) const noexcept;
    bool CanAdmitToLevel(LevelId) const noexcept;

    // Checks world tag, then index range, then the slot's alive flag, then the
    // generation -- in that order. Never observes or mutates storage for an
    // identity that fails any check, and callers cannot distinguish "destroyed"
    // from "belongs to another World".
    [[nodiscard]] bool IsAlive(EntityId id) const noexcept;
    // Records a request; only the release safe point applies it. The entity
    // stays alive, and observable, until then. A second request for an entity
    // already pending is a safe no-op that still reports true; an invalid,
    // stale, or foreign-world identity reports false and mutates nothing.
    bool DestroyEntity(EntityId id);

    // Local placement -----------------------------------------------------
    // Values in, copies out. No operation hands back a pointer or reference
    // into World-owned storage. A rejected read leaves `out` untouched.
    bool SetLocalTransform(EntityId id, const Math::Transform& local);
    [[nodiscard]] bool GetLocalTransform(EntityId id, Math::Transform& out) const;

    // Hierarchy -----------------------------------------------------------
    // Both participants must be alive, they must differ, and the assignment
    // must not close a cycle -- checked by walking the proposed parent's
    // ancestor chain. Any failure leaves every existing relationship exactly
    // as it was. A successful assignment dirties the child's subtree.
    // An entity whose destruction is already pending is still alive, so it is
    // a legal participant; the release flush detaches its children.
    bool SetParent(EntityId child, EntityId parent);
    // Makes an alive entity a root, keeping its local placement.
    bool ClearParent(EntityId child);
    // `out` is the invalid identity when the entity is a root, and is left
    // untouched when the entity itself is rejected.
    [[nodiscard]] bool GetParent(EntityId child, EntityId& out) const;

    // Synchronous owner-thread checked alternative to SetParent/ClearParent.
    // An exactly empty parent detaches. Participants must be live, open, in the
    // same Level and not pending destruction. No ownership/lifetime transfers.
    // KeepLocal preserves the exact local TRS; KeepWorld settles current placement
    // through the bounded capture path, then computes a representable local TRS.
    // Nonfinite, singular/ill-conditioned or sheared results reject InvalidArgument;
    // stale/closing participants cancel. Outstanding capture is InvalidTransition;
    // capture/allocation exhaustion is CapacityExceeded. Every failure preserves
    // parent/local values (settlement may refresh derived caches). No author hooks.
    // Legacy SetParent/ClearParent retain their more permissive semantics.
    Core::RuntimeResult TryReparent(EntityId child, EntityId parent, ReparentRule);

    // Technical storage channels (ADR-0035) -------------------------------
    // Fixed-capacity O(1) array of typed storages owned by World. Channels are
    // registered once at world/session setup and destroyed in strict reverse
    // slot order. DrawableStorage is registered at kDrawableStorageSlot (0).
    struct ResolvedEntitySlot final {
        std::uint32_t index = 0;
        std::uint32_t generation = 0;
        LevelId level{};
    };

    bool RegisterStorage(WorldStorageSlot slot, std::unique_ptr<IWorldStorage> storage) noexcept;
    [[nodiscard]] IWorldStorage* FindStorage(WorldStorageSlot slot) noexcept;
    [[nodiscard]] const IWorldStorage* FindStorage(WorldStorageSlot slot) const noexcept;

    template <typename T>
    [[nodiscard]] T* Storage(WorldStorageSlot slot) noexcept {
        return static_cast<T*>(FindStorage(slot));
    }
    template <typename T>
    [[nodiscard]] const T* Storage(WorldStorageSlot slot) const noexcept {
        return static_cast<const T*>(FindStorage(slot));
    }

    [[nodiscard]] bool ResolveAliveSlot(EntityId id, ResolvedEntitySlot& out) const noexcept;
    [[nodiscard]] bool TryReadExtractableSlot(std::uint32_t slotIndex, std::uint32_t generation,
                                              std::uint32_t& outLevelIndex,
                                              Math::Mat4& outWorldMatrix) const noexcept;

    // World placement -----------------------------------------------------
    // Recomputes the cached world placement of every entity whose own or
    // whose ancestor's placement changed since the last call, and clears the
    // dirty flags. A no-op on an empty or already-clean World.
    void UpdateTransforms();
    // Copy of the cached world placement as of the last UpdateTransforms call.
    [[nodiscard]] bool GetWorldMatrix(EntityId id, Math::Mat4& out) const;

    // Render extraction ---------------------------------------------------
    // Appends one item per alive drawable entity, in slot order, carrying
    // that entity's cached world placement and an identifier packed from its
    // index and generation. `const`: this reads World and writes only the
    // builder, which is what makes the Extract phase's read-only rule a
    // property of the type rather than a promise in a document (ADR-0009,
    // layer rule 09: L5 pushes down into L3).
    //
    // The snapshot has no population cap. Allocation failure is observable
    // and rejects the whole frame at the runtime boundary. World names no
    // view and no viewpoint: it fills items only. The identifier is one-way
    // by contract -- nothing may resolve an item back to an EntityId.
    void ExtractRenderScene(RenderCore::RenderSceneBuilder& builder) const;

    // Observability -------------------------------------------------------
    // Entities pending destruction are still alive, so they are counted by
    // both of these until the flush applies the release.
    [[nodiscard]] std::size_t AliveEntityCount() const noexcept;
    [[nodiscard]] std::size_t PendingDestroyCount() const noexcept;

private:
    friend class EngineRuntime::WorldContext;
    // Test-only access point to the engine-only lifecycle operations below,
    // used by the World test suite and standalone benchmark. Production code
    // must go through WorldContext.
    friend struct WorldTestAccess;

    Core::RuntimeResult CreateLevel(LevelDesc, LevelId&);
    Core::RuntimeResult PublishLevel(LevelId);
    void DeferInitialPublication() noexcept {
        levels_[0].published = false;
    }
    Core::RuntimeResult BeginLevelClose(LevelId);
    Core::RuntimeResult ReleaseLevel(LevelId);
    void CommitLevelVisibility() noexcept;
    struct LevelSlot {
        std::uint32_t generation = 1;
        bool active = false, closing = false, published = false, visible = true, retired = false,
             visibilityPending = false, desiredVisible = true;
    };
    const LevelSlot* FindLevel(LevelId) const noexcept;
    std::array<LevelSlot, 16> levels_{};
    [[nodiscard]] Core::RuntimeResult BeginPlay();
    void Tick(const Application::FrameTime& time);
    void FlushPendingRelease();
    void EndPlay() noexcept;

    // One entity's placement. Every math value is explicitly initialized: the
    // SIMD-aligned types default-construct to garbage on purpose.
    struct TransformRecord final {
        Math::Transform local = Math::Transform::Identity();
        Math::Mat4 world = Math::Mat4::Identity();
        EntityId parent{}; // invalid means root
        bool dirty = true; // world needs recomputation at the next update
    };

    // One storage slot. A newly appended slot starts at generation 1 and
    // CreateEntity never increments it -- the generation advances only when the
    // slot is released at the flush, which is exactly what makes every
    // outstanding identity for the previous occupancy permanently rejectable.
    // Appending at 0 instead would issue identities with generation == 0, which
    // is by definition the invalid identity.
    struct EntitySlot final {
        TransformRecord transform{};
        LevelId level{};
        std::uint32_t generation = 1;
        bool alive = false;
        bool pendingDestroy = false; // still alive until the release flush
    };

    // The single liveness predicate every operation routes through: returns
    // null unless the identity passes the world tag, index range, alive flag,
    // and generation checks in that order.
    [[nodiscard]] auto FindAliveSlot(EntityId id) noexcept -> EntitySlot*;
    [[nodiscard]] auto FindAliveSlot(EntityId id) const noexcept -> const EntitySlot*;

    enum class DirtyState : std::uint8_t { Unresolved, Clean, Dirty };
    std::vector<DirtyState> transformState_;
    std::vector<std::uint32_t> transformPath_;

    void Touch() noexcept {
        if (revision_ != UINT64_MAX)
            ++revision_;
    }
    std::uint64_t revision_ = 1;
    bool settlementInFlight_ = false;
    WorldId id_;
    WorldGeneration generation_;
    WorldPhase phase_ = WorldPhase::Created;
    double timeSeconds_ = 0.0;
    // Low 32 bits of Id(), stamped into every issued identity and checked first
    // by every operation. Asserted non-zero by the constructor.
    std::uint32_t worldTag_ = 0;
    std::vector<EntitySlot> slots_;
    std::vector<std::uint32_t> activeIndices_;
    std::vector<std::uint32_t> freeList_;
    std::vector<std::uint32_t> pendingDestroy_;
    std::array<std::unique_ptr<IWorldStorage>, kMaxWorldStorageChannels> storages_{};
};

} // namespace JetEngine::World
