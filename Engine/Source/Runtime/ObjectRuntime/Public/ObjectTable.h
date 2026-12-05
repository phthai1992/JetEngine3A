#pragma once
// @je-contract: Docs/Architecture/Contracts/object-runtime.md | @je-adr: 0011, 0012, 0013
#include "ClassInfo.h"
#include "Object.h"
#include "ObjectId.h"
#include "RuntimeResult.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace JetEngine::ObjectRuntime {
class ClassRegistry;
class ObjectAccess;
class ObjectControl;
class ObjectApplyScope;
class ObjectCloseAccess;
struct ObjectTableTestAccess;

namespace Detail {
struct ObjectRuntimeAttorney;
struct ObjectLifecycleAttorney;
} // namespace Detail

// Call-borrowed state. Factory transfers a fresh instance and may throw.
// Binder runs before identity publication, must not allocate and rejects by
// false. Escaping its noexcept contract terminates; it is not recoverable.
using ObjectFactory = Core::Owned<Object> (*)(void* state);
using ObjectBinder = bool (*)(Object&, ObjectId candidate, void* state) noexcept;

// Independent owned store. Only its owner retains this object/control; clients
// receive an ObjectAccess value with no route back to ownership (ADR-0012).
class ObjectTable final {
public:
    ObjectTable();
    ~ObjectTable();
    ObjectTable(const ObjectTable&) = delete;
    ObjectTable& operator=(const ObjectTable&) = delete;
    ObjectTable(ObjectTable&&) = delete;
    ObjectTable& operator=(ObjectTable&&) = delete;
    [[nodiscard]] ObjectAccess Access() noexcept;
    [[nodiscard]] ObjectControl Control() noexcept;
    [[nodiscard]] std::uint64_t Domain() const noexcept {
        return domain_;
    }
    [[nodiscard]] bool IsUsable() const noexcept {
        return domain_ != 0;
    }
    template <typename T, typename... Args> ObjectId Create(Args&&... args) {
        static_assert(std::is_base_of<Object, T>::value, "Create<T> requires Object.");
        if (!CanCreate()) {
            return {};
        } // before any constructor side effect
        return Adopt(Core::Owned<Object>(new T(std::forward<Args>(args)...)));
    }
    [[nodiscard]] ObjectId CreateByName(const ClassRegistry&, std::string_view);
    [[nodiscard]] Object* Resolve(ObjectId) noexcept;
    [[nodiscard]] const Object* Resolve(ObjectId) const noexcept;
    bool Destroy(ObjectId);
    [[nodiscard]] std::size_t AliveCount() const noexcept {
        return OnOwnerThread() ? aliveCount_ : 0;
    }
    [[nodiscard]] std::size_t PendingDestroyCount() const noexcept {
        return OnOwnerThread() ? pendingDestroyCount_ : 0;
    }
    [[nodiscard]] bool SafePointOpen() const noexcept {
        return OnOwnerThread() && safePointDepth_ != 0;
    }

private:
    friend struct Detail::ObjectRuntimeAttorney;
    friend struct Detail::ObjectLifecycleAttorney;
    static std::uint64_t IssueDomain(std::atomic<std::uint64_t>&) noexcept;
    bool OnOwnerThread() const noexcept {
        return std::this_thread::get_id() == ownerThread_;
    }
    bool CanCreate() const noexcept {
        return OnOwnerThread() && IsUsable() && !shuttingDown_ && safePointDepth_ == 0 &&
               !flushing_ && !admitting_;
    }
    [[nodiscard]] ObjectId Register(Object&);
    bool Unregister(ObjectId);
    bool DestroyImmediate(ObjectId);
    void FlushPendingDestroy();
    struct Slot final {
        // Exactly one of these is set while the slot is alive: `owned` in owned
        // mode, `borrowed` in registered mode.
        Core::Owned<Object> owned;
        Object* borrowed = nullptr;
        // Creation order, for reverse-order teardown. Slot index is not
        // creation order once the free list starts recycling.
        std::uint64_t sequence = 0;
        // 1 on a freshly appended slot; advanced only on release.
        std::uint32_t generation = 1;
        bool alive = false;
        bool pendingDestroy = false;
    };

    // A slot that reaches this generation is retired instead of wrapping:
    // wrapping would revalidate every identity ever issued for that slot in one
    // step, which is the precise failure this design exists to prevent. The
    // cost is one slot after roughly four billion release cycles of that single
    // slot (research R5).
    static constexpr std::uint32_t kRetirementGeneration = 0xFFFFFFFFU;
    static constexpr std::uint32_t kNoSlot = 0xFFFFFFFFU;

    ObjectId Adopt(Core::Owned<Object> instance);
    Core::RuntimeResult CreateInitialized(ObjectFactory, void*, ObjectBinder, void*, ObjectId&);
    std::uint32_t AcquireSlot();
    void AbandonCandidate(std::uint32_t index) noexcept;
    void ReleaseSlot(std::uint32_t index);
    [[nodiscard]] Slot* FindAliveSlot(ObjectId id) noexcept;
    [[nodiscard]] const Slot* FindAliveSlot(ObjectId id) const noexcept;

    // Test-only, reached through ObjectTableTestAccess. See that header.
    void ForceSlotGenerationForTest(std::uint32_t index, std::uint32_t generation) noexcept;
    [[nodiscard]] std::size_t FreeSlotCountForTest() const noexcept {
        return freeList_.size();
    }
    [[nodiscard]] std::size_t SlotCountForTest() const noexcept {
        return slots_.size();
    }

    const std::uint64_t domain_;
    const std::thread::id ownerThread_ = std::this_thread::get_id();
    std::vector<Slot> slots_;
    std::vector<std::uint32_t> freeList_;
    std::vector<std::uint32_t> pendingDestroy_;
    std::uint64_t nextSequence_ = 0;
    std::uint64_t nextEpoch_ = 1;
    std::uint64_t activeEpoch_ = 0;
    std::size_t aliveCount_ = 0;
    std::size_t pendingDestroyCount_ = 0;
    std::uint32_t safePointDepth_ = 0;
    bool closeAccessActive_ = false;
    bool shuttingDown_ = false;
    bool flushing_ = false;
    bool admitting_ = false;
};

class ObjectAccess final {
public:
    // Output is unchanged on failure. Constructor/binder see no published Id;
    // no callbacks run here. This seat grants no apply/control authority.
    Core::RuntimeResult CreateInitialized(ObjectFactory factory, void* factoryState,
                                          ObjectBinder binder, void* bindState,
                                          ObjectId& out) const;
    template <typename T, typename... Args> ObjectId Create(Args&&... args) const {
        return table_->Create<T>(std::forward<Args>(args)...);
    }
    ObjectId CreateByName(const ClassRegistry& registry, std::string_view name) const {
        return table_->CreateByName(registry, name);
    }
    Object* Resolve(ObjectId id) const noexcept {
        return table_->Resolve(id);
    }
    bool Destroy(ObjectId id) const {
        return table_->Destroy(id);
    }
    std::size_t AliveCount() const noexcept {
        return table_->AliveCount();
    }
    std::size_t PendingDestroyCount() const noexcept {
        return table_->PendingDestroyCount();
    }

private:
    friend class ObjectTable;
    explicit ObjectAccess(ObjectTable& table) noexcept : table_(&table) {
    }
    ObjectTable* table_;
};

// Copyable, session-bound borrow. A copy does not extend its store/thread/epoch.
class ObjectCloseAccess final {
public:
    ObjectCloseAccess() = default; // invalid value for optional client storage
    [[nodiscard]] bool IsActive() const noexcept;
    bool DestroyImmediate(ObjectId id) const;

private:
    friend class ObjectApplyScope;
    ObjectCloseAccess(ObjectTable& table, std::uint64_t epoch) noexcept
        : table_(&table), epoch_(epoch) {
    }
    ObjectTable* table_ = nullptr;
    std::uint64_t epoch_ = 0;
};

class ObjectApplyScope final {
public:
    ~ObjectApplyScope();
    ObjectApplyScope(const ObjectApplyScope&) = delete;
    ObjectApplyScope& operator=(const ObjectApplyScope&) = delete;
    ObjectApplyScope(ObjectApplyScope&&) = delete;
    ObjectApplyScope& operator=(ObjectApplyScope&&) = delete;
    [[nodiscard]] bool IsActive() const noexcept {
        return epoch_ != 0;
    }
    [[nodiscard]] ObjectCloseAccess CloseAccess() const noexcept;
    void ExpireCloseAccess() noexcept;

private:
    friend class ObjectControl;
    ObjectApplyScope(ObjectTable&, bool close) noexcept;
    ObjectTable* table_;
    std::uint64_t epoch_ = 0;
};

class ObjectControl final {
public:
    [[nodiscard]] ObjectApplyScope OpenApplyScope() const noexcept {
        return ObjectApplyScope(*table_, false);
    }
    [[nodiscard]] ObjectApplyScope OpenCloseScope() const noexcept {
        return ObjectApplyScope(*table_, true);
    }
    ObjectId Register(Object& object) const;
    bool Unregister(ObjectId id) const;
    bool DestroyImmediate(ObjectId id) const;
    bool FlushPendingDestroy() const;
    void BeginShutdown() const noexcept;
    void DestroyAll() const;
    [[nodiscard]] std::size_t RegisteredCount() const noexcept;
    void CloseRegistrations() const;

private:
    friend class ObjectTable;
    explicit ObjectControl(ObjectTable& table) noexcept : table_(&table) {
    }
    ObjectTable* table_;
};

inline ObjectAccess ObjectTable::Access() noexcept {
    return ObjectAccess(*this);
}
inline ObjectControl ObjectTable::Control() noexcept {
    return ObjectControl(*this);
}

namespace Detail {
struct ObjectRuntimeAttorney final {
private:
    friend class ::JetEngine::ObjectRuntime::ObjectAccess;
    friend class ::JetEngine::ObjectRuntime::ObjectControl;
    friend class ::JetEngine::ObjectRuntime::ObjectApplyScope;

    static Core::RuntimeResult CreateInitialized(ObjectTable& table, ObjectFactory factory,
                                                  void* factoryState, ObjectBinder binder,
                                                  void* bindState, ObjectId& out) {
        return table.CreateInitialized(factory, factoryState, binder, bindState, out);
    }
    static bool OnOwnerThread(const ObjectTable& table) noexcept {
        return table.OnOwnerThread();
    }
    static std::uint32_t GetSafePointDepth(const ObjectTable& table) noexcept {
        return table.safePointDepth_;
    }
    static void SetSafePointDepth(ObjectTable& table, std::uint32_t depth) noexcept {
        table.safePointDepth_ = depth;
    }
    static std::uint64_t GetNextEpoch(const ObjectTable& table) noexcept {
        return table.nextEpoch_;
    }
    static void SetNextEpoch(ObjectTable& table, std::uint64_t epoch) noexcept {
        table.nextEpoch_ = epoch;
    }
    static void SetActiveEpoch(ObjectTable& table, std::uint64_t epoch) noexcept {
        table.activeEpoch_ = epoch;
    }
    static void SetCloseAccessActive(ObjectTable& table, bool active) noexcept {
        table.closeAccessActive_ = active;
    }
    static bool GetCloseAccessActive(const ObjectTable& table) noexcept {
        return table.closeAccessActive_;
    }
    static bool SafePointOpen(const ObjectTable& table) noexcept {
        return table.SafePointOpen();
    }
    static bool DestroyImmediate(ObjectTable& table, ObjectId id) {
        return table.DestroyImmediate(id);
    }
    static ObjectId Register(ObjectTable& table, Object& object) {
        return table.Register(object);
    }
    static bool Unregister(ObjectTable& table, ObjectId id) { return table.Unregister(id); }
    static void FlushPendingDestroy(ObjectTable& table) { table.FlushPendingDestroy(); }
    static void SetShuttingDown(ObjectTable& table, bool shuttingDown) noexcept { table.shuttingDown_ = shuttingDown; }
    static const std::vector<ObjectTable::Slot>& GetSlots(const ObjectTable& table) noexcept { return table.slots_; }
};

struct ObjectLifecycleAttorney final {
private:
    friend class ::JetEngine::ObjectRuntime::ObjectCloseAccess;
    friend struct ::JetEngine::ObjectRuntime::ObjectTableTestAccess;

    static std::uint64_t IssueDomain(std::atomic<std::uint64_t>& model) noexcept { return ObjectTable::IssueDomain(model); }
    static constexpr std::uint32_t RetirementGeneration() noexcept { return ObjectTable::kRetirementGeneration; }
    static void ForceSlotGeneration(ObjectTable& table, std::uint32_t index, std::uint32_t generation) noexcept {
        table.ForceSlotGenerationForTest(index, generation);
    }
    static std::size_t FreeSlotCount(const ObjectTable& table) noexcept { return table.FreeSlotCountForTest(); }
    static std::size_t SlotCount(const ObjectTable& table) noexcept { return table.SlotCountForTest(); }
    static bool OnOwnerThread(const ObjectTable& table) noexcept { return table.OnOwnerThread(); }
    static std::uint64_t GetActiveEpoch(const ObjectTable& table) noexcept { return table.activeEpoch_; }
    static bool GetCloseAccessActive(const ObjectTable& table) noexcept { return table.closeAccessActive_; }
    static bool DestroyImmediate(ObjectTable& table, ObjectId id) { return table.DestroyImmediate(id); }
};
} // namespace Detail

inline Core::RuntimeResult ObjectAccess::CreateInitialized(ObjectFactory factory, void* factoryState,
                                                          ObjectBinder binder, void* bindState,
                                                          ObjectId& out) const {
    return Detail::ObjectRuntimeAttorney::CreateInitialized(*table_, factory, factoryState, binder, bindState, out);
}
inline ObjectId ObjectControl::Register(Object& object) const {
    return Detail::ObjectRuntimeAttorney::Register(*table_, object);
}
inline bool ObjectControl::Unregister(ObjectId id) const {
    return Detail::ObjectRuntimeAttorney::Unregister(*table_, id);
}
inline bool ObjectControl::DestroyImmediate(ObjectId id) const {
    return Detail::ObjectRuntimeAttorney::DestroyImmediate(*table_, id);
}

} // namespace JetEngine::ObjectRuntime
