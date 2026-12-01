#include "World.h"

#include "FrameTime.h"
#include "RenderSceneBuilder.h"

#include <cassert>
#include <algorithm>
#include <limits>
#include <atomic>
#include <new>

namespace JetEngine::World {

struct World::SettlementWork::Data final {
    struct Row final {
        std::uint32_t source = 0, parent = UINT32_MAX, generation = 0;
        TransformRecord transform{};
        bool drawable = false;
    };
    WorldId id{};
    WorldGeneration generation = 0;
    std::uint64_t revision = 0;
    std::vector<Row> rows;
    std::vector<DirtyState> state;
    std::vector<std::uint32_t> path, drawables;
    std::atomic<bool> prepared{false};
};
World::SettlementWork::SettlementWork() = default;
World::SettlementWork::~SettlementWork() = default;
World::SettlementWork::SettlementWork(SettlementWork&&) noexcept = default;
World::SettlementWork& World::SettlementWork::operator=(SettlementWork&&) noexcept = default;
std::array<World::SettlementWork::MemoryRange, 8> World::SettlementWork::Access() const noexcept {
    std::array<MemoryRange, 8> ranges{};
    if (!data_)
        return ranges;
    ranges[0] = {reinterpret_cast<std::uintptr_t>(data_.get()), sizeof(Data), true};
    ranges[1] = {reinterpret_cast<std::uintptr_t>(data_->rows.data()),
                 data_->rows.capacity() * sizeof(Data::Row), true};
    ranges[2] = {reinterpret_cast<std::uintptr_t>(data_->state.data()),
                 data_->state.capacity() * sizeof(DirtyState), true};
    ranges[3] = {reinterpret_cast<std::uintptr_t>(data_->path.data()),
                 data_->path.capacity() * sizeof(std::uint32_t), true};
    ranges[4] = {reinterpret_cast<std::uintptr_t>(data_->drawables.data()),
                 data_->drawables.capacity() * sizeof(std::uint32_t), true};
    return ranges;
}
Core::RuntimeResult World::CaptureSettlement(SettlementWork& output) {
    if (output.data_ || settlementInFlight_)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "World.Capture", "Settlement already outstanding.");
    constexpr auto rowBytes =
        sizeof(SettlementWork::Data::Row) + sizeof(DirtyState) + 2 * sizeof(std::uint32_t);
    if (revision_ == UINT64_MAX ||
        activeIndices_.size() > (4 * 1024 * 1024 - sizeof(SettlementWork::Data)) / rowBytes)
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::CapacityExceeded, "World.Capture",
            "Settlement snapshot budget exhausted.", Core::RuntimeResultSeverity::Recoverable);
    try {
        auto captured = std::make_unique<SettlementWork::Data>();
        captured->id = id_;
        captured->generation = generation_;
        captured->revision = revision_;
        const auto count = activeIndices_.size();
        captured->rows.reserve(count);
        captured->state.resize(count, DirtyState::Unresolved);
        captured->path.reserve(count);
        captured->drawables.reserve(count);
        // Compact live rows avoid copying sparse high-water slots or unrelated
        // render content. Parent indices refer only to this immutable capture.
        for (const auto source : activeIndices_) {
            const auto& slot = slots_[source];
            std::uint32_t parent = UINT32_MAX;
            if (FindAliveSlot(slot.transform.parent))
                parent = static_cast<std::uint32_t>(std::lower_bound(activeIndices_.begin(),
                                                                     activeIndices_.end(),
                                                                     slot.transform.parent.index) -
                                                    activeIndices_.begin());
            captured->rows.push_back(
                {source, parent, slot.generation, slot.transform, slot.drawable});
        }
        output.data_ = std::move(captured);
        settlementInFlight_ = true;
    } catch (const std::bad_alloc&) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded,
                                            "World.Capture", "Settlement allocation failed.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    return Core::RuntimeResult::Success();
}
void World::Prepare(SettlementWork& work) {
    if (!work.data_ || work.data_->prepared.load(std::memory_order_acquire))
        return;
    auto& data = *work.data_;
    for (std::uint32_t index = 0; index < data.rows.size(); ++index) {
        if (data.state[index] != DirtyState::Unresolved)
            continue;
        auto current = index;
        while (data.state[current] == DirtyState::Unresolved) {
            data.path.push_back(current);
            const auto parent = data.rows[current].parent;
            if (parent == UINT32_MAX)
                break;
            current = parent;
        }
        while (!data.path.empty()) {
            const auto child = data.path.back();
            data.path.pop_back();
            auto& row = data.rows[child];
            const bool dirty = row.transform.dirty || (row.parent != UINT32_MAX &&
                                                       data.state[row.parent] == DirtyState::Dirty);
            if (dirty) {
                const auto local = ToWorldMatrix(row.transform.local);
                row.transform.world = row.parent != UINT32_MAX
                                          ? data.rows[row.parent].transform.world * local
                                          : local;
            }
            data.state[child] = dirty ? DirtyState::Dirty : DirtyState::Clean;
            row.transform.dirty = false;
        }
    }
    for (const auto& row : data.rows)
        if (row.drawable)
            data.drawables.push_back(row.source);
    data.prepared.store(true, std::memory_order_release);
}
Core::RuntimeResult World::ApplySettlement(SettlementWork& work) {
    if (!work.data_ || !work.data_->prepared.load(std::memory_order_acquire))
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "World.Apply", "Preparation is not fenced.");
    auto& data = *work.data_;
    if (data.id != id_ || data.generation != generation_)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "World.Apply",
                                            "Foreign settlement.");
    settlementInFlight_ = false;
    if (data.revision != revision_) {
        work.data_.reset();
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled, "World.Apply",
                                            "Captured placement is stale.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    for (const auto& row : data.rows)
        if (row.source >= slots_.size() || !slots_[row.source].alive ||
            slots_[row.source].generation != row.generation) {
            work.data_.reset();
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled, "World.Apply",
                                                "Captured entity generation is stale.",
                                                Core::RuntimeResultSeverity::Recoverable);
        }
    for (std::size_t row = 0; row < data.rows.size(); ++row) {
        auto& target = slots_[data.rows[row].source].transform;
        if (data.state[row] == DirtyState::Dirty)
            target.world = data.rows[row].transform.world;
        target.dirty = false;
    }
    drawableIndices_.swap(data.drawables);
    work.data_.reset();
    Touch();
    return Core::RuntimeResult::Success();
}

World::World(WorldId id, WorldGeneration generation) noexcept
    : id_(id), generation_(generation),
      worldTag_(static_cast<std::uint32_t>(id.Value() & 0xFFFFFFFFull)) {
    // A zero tag would stamp world = 0 into every identity this World issues,
    // making them all read as invalid instead of making operations reject --
    // silent and hard to diagnose, so it is a precondition, not a result.
    // WorldContext issues ids from 1 upward; this guards hand-constructed
    // Worlds in tests.
    levels_[0].active = true;
    levels_[0].published = true;
    assert(worldTag_ != 0 && "A World's WorldId must have non-zero low 32 bits.");
}

namespace {
Core::RuntimeResult LevelFailure(Core::RuntimeResultCode code) {
    return Core::RuntimeResult::Failure(code, "World.Level", "Native Level operation rejected.",
                                        Core::RuntimeResultSeverity::Recoverable);
}
}
const World::LevelSlot* World::FindLevel(LevelId id) const noexcept {
    if (!id.IsValid() || id.world != id_ || id.worldGeneration != generation_)
        return nullptr;
    const auto& s = levels_[id.index];
    return s.active && !s.retired && s.generation == id.generation ? &s : nullptr;
}
bool World::IsLevelAlive(LevelId id) const noexcept {
    return FindLevel(id) != nullptr;
}
bool World::IsLevelOpen(LevelId id) const noexcept {
    auto* s = FindLevel(id);
    return s && !s->closing;
}
bool World::CanAdmitToLevel(LevelId id) const noexcept {
    return (phase_ == WorldPhase::Created || phase_ == WorldPhase::Playing) && IsLevelOpen(id);
}
bool World::IsLevelPublished(LevelId id) const noexcept {
    auto* s = FindLevel(id);
    return s && s->published && !s->closing;
}
LevelId World::EntityLevel(EntityId id) const noexcept {
    const auto* s = FindAliveSlot(id);
    return s ? s->level : LevelId{};
}
Core::RuntimeResult World::CreateLevel(LevelDesc desc, LevelId& out) {
    if (phase_ != WorldPhase::Created && phase_ != WorldPhase::Playing)
        return LevelFailure(Core::RuntimeResultCode::InvalidTransition);
    for (std::uint32_t i = 1; i < levels_.size(); ++i) {
        auto& s = levels_[i];
        if (!s.active && !s.retired) {
            s.active = true;
            s.closing = false;
            s.published = desc.published;
            s.visible = desc.visible;
            s.visibilityPending = false;
            s.desiredVisible = desc.visible;
            Touch();
            out = {id_, generation_, i, s.generation};
            return Core::RuntimeResult::Success();
        }
    }
    return LevelFailure(Core::RuntimeResultCode::CapacityExceeded);
}
Core::RuntimeResult World::PublishLevel(LevelId id) {
    auto* found = FindLevel(id);
    if (!found || found->closing)
        return LevelFailure(Core::RuntimeResultCode::InvalidTransition);
    levels_[id.index].published = true;
    Touch();
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult World::QueueLevelVisible(LevelId id, bool visible) {
    auto* found = FindLevel(id);
    if (!found || found->closing)
        return LevelFailure(Core::RuntimeResultCode::InvalidTransition);
    auto& slot = levels_[id.index];
    slot.desiredVisible = visible;
    slot.visibilityPending = true;
    return Core::RuntimeResult::Success();
}
void World::CommitLevelVisibility() noexcept {
    for (auto& slot : levels_)
        if (slot.visibilityPending) {
            slot.visibilityPending = false;
            if (slot.active && !slot.closing && slot.visible != slot.desiredVisible) {
                slot.visible = slot.desiredVisible;
                Touch();
            }
        }
}
Core::RuntimeResult World::BeginLevelClose(LevelId id) {
    if (!FindLevel(id) || id.index == 0)
        return LevelFailure(Core::RuntimeResultCode::InvalidTransition);
    std::size_t needed = 0;
    for (auto index : activeIndices_)
        if (slots_[index].level == id && !slots_[index].pendingDestroy)
            ++needed;
    // Reserve before committing logical close; allocation failure changes nothing.
    pendingDestroy_.reserve(pendingDestroy_.size() + needed);
    auto& s = levels_[id.index];
    s.closing = true;
    s.published = false;
    Touch();
    for (auto index : activeIndices_)
        if (slots_[index].level == id)
            DestroyEntity({worldTag_, index, slots_[index].generation});
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult World::ReleaseLevel(LevelId id) {
    auto* found = FindLevel(id);
    if (!found || id.index == 0 || !found->closing)
        return LevelFailure(Core::RuntimeResultCode::InvalidTransition);
    for (auto index : activeIndices_)
        if (slots_[index].level == id)
            return LevelFailure(Core::RuntimeResultCode::InvalidTransition);
    auto& s = levels_[id.index];
    s.active = false;
    s.closing = false;
    s.published = false;
    if (s.generation == UINT32_MAX)
        s.retired = true;
    else
        ++s.generation;
    Touch();
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult World::BeginPlay() {
    phase_ = WorldPhase::Playing;
    timeSeconds_ = 0.0;
    return Core::RuntimeResult::Success();
}

void World::Tick(const Application::FrameTime& time) {
    timeSeconds_ += time.deltaSeconds;
}

auto World::FindAliveSlot(EntityId id) noexcept -> EntitySlot* {
    const auto* slot = static_cast<const World*>(this)->FindAliveSlot(id);
    return const_cast<EntitySlot*>(slot);
}

auto World::FindAliveSlot(EntityId id) const noexcept -> const EntitySlot* {
    // Order matters: the world tag first, so an identity from another World is
    // rejected before its index is ever used to touch this World's storage.
    if (id.world != worldTag_) {
        return nullptr;
    }
    if (id.index >= slots_.size()) {
        return nullptr;
    }
    const EntitySlot& slot = slots_[id.index];
    if (!slot.alive) {
        return nullptr;
    }
    if (slot.generation != id.generation) {
        return nullptr;
    }
    return &slot;
}

EntityId World::CreateEntity() {
    return CreateEntity(PersistentLevel());
}
EntityId World::CreateEntity(LevelId level) {
    const auto* group = FindLevel(level);
    if (!group || group->closing)
        return {};
    // FR-008: no new objects once the World is ending play or destroyed.
    if (phase_ != WorldPhase::Created && phase_ != WorldPhase::Playing) {
        return EntityId{};
    }

    if (freeList_.empty() && slots_.size() >= std::numeric_limits<std::uint32_t>::max())
        return {};
    if (activeIndices_.size() == activeIndices_.capacity()) {
        activeIndices_.reserve(activeIndices_.empty() ? 8 : activeIndices_.size() * 2);
    }
    std::uint32_t index = 0;
    if (!freeList_.empty()) {
        index = freeList_.back();
        freeList_.pop_back();
    } else {
        index = static_cast<std::uint32_t>(slots_.size());
        slots_.emplace_back();
    }

    activeIndices_.insert(std::lower_bound(activeIndices_.begin(), activeIndices_.end(), index),
                          index);
    EntitySlot& slot = slots_[index];
    Touch();
    slot.alive = true;
    slot.level = level;
    slot.pendingDestroy = false;
    // Explicit identity placement: a recycled slot must not inherit anything
    // from its previous occupant, and the math types do not zero themselves.
    slot.transform = TransformRecord{};
    slot.drawable = false;
    // The generation is whatever this slot already carries -- 1 for a freshly
    // appended slot, or the value its release assigned. Creation never bumps it.
    return EntityId{worldTag_, index, slot.generation};
}

bool World::IsAlive(EntityId id) const noexcept {
    return FindAliveSlot(id) != nullptr;
}

bool World::DestroyEntity(EntityId id) {
    EntitySlot* slot = FindAliveSlot(id);
    if (slot == nullptr) {
        return false;
    }
    // Already scheduled: the destruction is and remains queued, so this is a
    // safe no-op rather than a rejection, and it must not queue the slot twice.
    if (slot->pendingDestroy) {
        return true;
    }
    pendingDestroy_.push_back(id.index);
    // Reserve/commit the queue entry before publishing pending state, so a
    // rejected allocation leaves the request retryable at checked cleanup.
    Touch();
    slot->pendingDestroy = true;
    return true;
}

bool World::SetLocalTransform(EntityId id, const Math::Transform& local) {
    EntitySlot* slot = FindAliveSlot(id);
    if (slot == nullptr) {
        return false;
    }
    Touch();
    slot->transform.local = local;
    slot->transform.dirty = true;
    return true;
}

bool World::GetLocalTransform(EntityId id, Math::Transform& out) const {
    const EntitySlot* slot = FindAliveSlot(id);
    if (slot == nullptr) {
        return false;
    }
    out = slot->transform.local;
    return true;
}

bool World::SetParent(EntityId child, EntityId parent) {
    const EntitySlot* childSlot = FindAliveSlot(child);
    if (childSlot == nullptr) {
        return false;
    }
    if (FindAliveSlot(parent) == nullptr) {
        return false;
    }
    if (child == parent || EntityLevel(child) != EntityLevel(parent)) {
        return false;
    }

    // Walk the proposed parent's ancestors. Reaching the child means the
    // assignment would close a cycle, directly or transitively. The walk
    // terminates because the existing relationships are already acyclic.
    for (const EntitySlot* ancestor = FindAliveSlot(parent); ancestor != nullptr;) {
        const EntityId ancestorParent = ancestor->transform.parent;
        if (ancestorParent == child) {
            return false;
        }
        ancestor = FindAliveSlot(ancestorParent);
    }

    EntitySlot& slot = slots_[child.index];
    Touch();
    slot.transform.parent = parent;
    slot.transform.dirty = true;
    return true;
}

bool World::ClearParent(EntityId child) {
    EntitySlot* slot = FindAliveSlot(child);
    if (slot == nullptr) {
        return false;
    }
    Touch();
    slot->transform.parent = EntityId{};
    slot->transform.dirty = true;
    return true;
}

bool World::GetParent(EntityId child, EntityId& out) const {
    const EntitySlot* slot = FindAliveSlot(child);
    if (slot == nullptr) {
        return false;
    }
    out = slot->transform.parent;
    return true;
}

bool World::SetDrawable(EntityId id, bool drawable) {
    EntitySlot* slot = FindAliveSlot(id);
    if (slot == nullptr) {
        return false;
    }
    Touch();
    if (drawable != slot->drawable) {
        const auto position =
            std::lower_bound(drawableIndices_.begin(), drawableIndices_.end(), id.index);
        if (drawable)
            drawableIndices_.insert(position, id.index);
        else
            drawableIndices_.erase(position);
    }
    slot->drawable = drawable;
    if (!drawable && id.index < renderContent_.size())
        renderContent_[id.index] = {};
    return true;
}
bool World::SetRenderContent(EntityId id, RenderCore::RenderContent content) {
    if (!FindAliveSlot(id) || content.IsMixedOrPartial())
        return false;
    try {
        if (renderContent_.size() < slots_.size())
            renderContent_.resize(slots_.size());
    } catch (const std::bad_alloc&) {
        return false;
    }
    Touch();
    renderContent_[id.index] = {id.generation, content};
    return true;
}

bool World::IsDrawable(EntityId id) const noexcept {
    const EntitySlot* slot = FindAliveSlot(id);
    return slot != nullptr && slot->drawable;
}

bool World::GetWorldMatrix(EntityId id, Math::Mat4& out) const {
    const EntitySlot* slot = FindAliveSlot(id);
    if (slot == nullptr) {
        return false;
    }
    out = slot->transform.world;
    return true;
}

void World::UpdateTransforms() {
    Touch();
    // Retained storage: each live ancestor is evaluated once, parents first.
    transformState_.resize(slots_.size(), DirtyState::Unresolved);
    for (const auto index : activeIndices_)
        transformState_[index] = DirtyState::Unresolved;
    // Complete every allocation before clearing any dirty flag. If growth
    // fails, retrying must still observe all ancestor changes.
    transformPath_.reserve(activeIndices_.size());
    transformPath_.clear();
    for (const auto index : activeIndices_) {
        if (transformState_[index] != DirtyState::Unresolved)
            continue;
        auto& root = slots_[index].transform;
        if (!FindAliveSlot(root.parent)) {
            if (root.dirty)
                root.world = ToWorldMatrix(root.local);
            transformState_[index] = root.dirty ? DirtyState::Dirty : DirtyState::Clean;
            root.dirty = false;
            continue;
        }
        auto current = index;
        while (transformState_[current] == DirtyState::Unresolved) {
            transformPath_.push_back(current);
            const auto parent = slots_[current].transform.parent;
            if (!FindAliveSlot(parent))
                break;
            current = parent.index;
        }
        while (!transformPath_.empty()) {
            const auto child = transformPath_.back();
            transformPath_.pop_back();
            auto& transform = slots_[child].transform;
            const auto parent = transform.parent;
            const bool hasParent = FindAliveSlot(parent) != nullptr;
            const bool dirty = transform.dirty ||
                               (hasParent && transformState_[parent.index] == DirtyState::Dirty);
            if (dirty) {
                const auto local = ToWorldMatrix(transform.local);
                transform.world = hasParent ? slots_[parent.index].transform.world * local : local;
            }
            transformState_[child] = dirty ? DirtyState::Dirty : DirtyState::Clean;
            transform.dirty = false;
        }
    }
}

void World::ExtractRenderScene(RenderCore::RenderSceneBuilder& builder) const {
    for (const auto index : drawableIndices_) {
        const EntitySlot& slot = slots_[index];
        const auto* group = FindLevel(slot.level);
        if (!slot.alive || !slot.drawable || !group || !group->published || group->closing ||
            !group->visible) {
            continue;
        }
        // Index in the low 32 bits, generation in the high 32 (research R5).
        // The world tag is dropped: a snapshot never spans two Worlds. The
        // value is opaque and one-way -- no inverse exists, and none may be
        // added, because resolving an item back to an entity is exactly what
        // the value-snapshot rule forbids.
        const std::uint64_t objectId = (static_cast<std::uint64_t>(slot.generation) << 32U) | index;
        const auto content =
            index < renderContent_.size() && renderContent_[index].generation == slot.generation
                ? renderContent_[index].content
                : RenderCore::RenderContent{};
        if (!builder.AddScopedItem(slot.level.index, objectId, slot.transform.world, content))
            break;
    }
}

std::size_t World::AliveEntityCount() const noexcept {
    return activeIndices_.size();
}

std::size_t World::PendingDestroyCount() const noexcept {
    return pendingDestroy_.size();
}

void World::FlushPendingRelease() {
    if (pendingDestroy_.empty())
        return;
    Touch();
    freeList_.reserve(freeList_.size() + pendingDestroy_.size());
    // Resolve all detachments before changing generations. One scan per batch.
    for (const auto active : activeIndices_) {
        auto& candidate = slots_[active];
        if (!candidate.alive)
            continue;
        const auto* parent = FindAliveSlot(candidate.transform.parent);
        if (parent && parent->pendingDestroy) {
            candidate.transform.parent = EntityId{};
            candidate.transform.dirty = true;
        }
    }
    for (const std::uint32_t index : pendingDestroy_) {
        EntitySlot& slot = slots_[index];
        if (!slot.alive) {
            continue;
        }

        slot.alive = false;
        slot.pendingDestroy = false;
        slot.transform = TransformRecord{};
        slot.drawable = false;
        if (index < renderContent_.size())
            renderContent_[index] = {};
        // The generation advances here and only here: every identity issued for
        // this occupancy is now permanently rejectable (FR-006).
        if (slot.generation != std::numeric_limits<std::uint32_t>::max()) {
            ++slot.generation;
            freeList_.push_back(index);
        } // Saturated slots retire permanently; stale identities never alias.
    }
    const auto dead = [this](std::uint32_t index) {
        return !slots_[index].alive;
    };
    activeIndices_.erase(std::remove_if(activeIndices_.begin(), activeIndices_.end(), dead),
                         activeIndices_.end());
    drawableIndices_.erase(std::remove_if(drawableIndices_.begin(), drawableIndices_.end(), dead),
                           drawableIndices_.end());
    pendingDestroy_.clear();
}

void World::EndPlay() noexcept {
    Touch();
    phase_ = WorldPhase::EndingPlay;
}

} // namespace JetEngine::World
