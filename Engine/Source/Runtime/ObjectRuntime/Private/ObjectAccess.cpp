#include "ObjectTable.h"
#include <cstdio>

namespace JetEngine::ObjectRuntime {
using namespace Detail;

ObjectApplyScope::ObjectApplyScope(ObjectTable& table, bool close) noexcept : table_(&table) {
    if (!ObjectRuntimeAttorney::OnOwnerThread(table) || ObjectRuntimeAttorney::GetSafePointDepth(table) != 0 || ObjectRuntimeAttorney::GetNextEpoch(table) == 0) {
        return;
    }
    epoch_ = ObjectRuntimeAttorney::GetNextEpoch(table);
    ObjectRuntimeAttorney::SetNextEpoch(table, epoch_ == UINT64_MAX ? 0 : epoch_ + 1);
    ObjectRuntimeAttorney::SetActiveEpoch(table, epoch_);
    ObjectRuntimeAttorney::SetSafePointDepth(table, 1);
    ObjectRuntimeAttorney::SetCloseAccessActive(table, close);
}
ObjectApplyScope::~ObjectApplyScope() {
    if (!epoch_) {
        return;
    }
    ObjectRuntimeAttorney::SetCloseAccessActive(*table_, false);
    ObjectRuntimeAttorney::SetActiveEpoch(*table_, 0);
    ObjectRuntimeAttorney::SetSafePointDepth(*table_, 0);
}
ObjectCloseAccess ObjectApplyScope::CloseAccess() const noexcept {
    return epoch_ && ObjectRuntimeAttorney::OnOwnerThread(*table_) && ObjectRuntimeAttorney::GetCloseAccessActive(*table_)
               ? ObjectCloseAccess(*table_, epoch_)
               : ObjectCloseAccess{};
}
void ObjectApplyScope::ExpireCloseAccess() noexcept {
    if (epoch_ && ObjectRuntimeAttorney::OnOwnerThread(*table_)) {
        ObjectRuntimeAttorney::SetCloseAccessActive(*table_, false);
    }
}
bool ObjectCloseAccess::IsActive() const noexcept {
    return table_ && ObjectLifecycleAttorney::OnOwnerThread(*table_) && epoch_ != 0 && ObjectLifecycleAttorney::GetActiveEpoch(*table_) == epoch_ &&
           ObjectLifecycleAttorney::GetCloseAccessActive(*table_);
}
bool ObjectCloseAccess::DestroyImmediate(ObjectId id) const {
    return IsActive() && ObjectLifecycleAttorney::DestroyImmediate(*table_, id);
}
bool ObjectControl::FlushPendingDestroy() const {
    if (!ObjectRuntimeAttorney::OnOwnerThread(*table_)) {
        return false;
    }
    if (ObjectRuntimeAttorney::SafePointOpen(*table_)) {
        ObjectRuntimeAttorney::FlushPendingDestroy(*table_);
        return true;
    }
    auto scope = OpenApplyScope();
    if (!scope.IsActive()) {
        return false;
    }
    ObjectRuntimeAttorney::FlushPendingDestroy(*table_);
    return true;
}
void ObjectControl::BeginShutdown() const noexcept {
    if (ObjectRuntimeAttorney::OnOwnerThread(*table_)) {
        ObjectRuntimeAttorney::SetShuttingDown(*table_, true);
    }
}
void ObjectControl::DestroyAll() const {
    if (!ObjectRuntimeAttorney::OnOwnerThread(*table_)) {
        return;
    }
    const auto& slots = ObjectRuntimeAttorney::GetSlots(*table_);
    for (std::size_t index = 0; index < slots.size(); ++index) {
        const auto& slot = slots[index];
        if (slot.alive && slot.owned) {
            table_->Destroy(
                ObjectId{table_->Domain(), static_cast<std::uint32_t>(index), slot.generation});
        }
    }
    (void)FlushPendingDestroy();
}
std::size_t ObjectControl::RegisteredCount() const noexcept {
    if (!ObjectRuntimeAttorney::OnOwnerThread(*table_)) {
        return 0;
    }
    std::size_t count = 0;
    for (const auto& slot : ObjectRuntimeAttorney::GetSlots(*table_)) {
        if (slot.alive && slot.borrowed) {
            ++count;
        }
    }
    return count;
}
void ObjectControl::CloseRegistrations() const {
    if (!ObjectRuntimeAttorney::OnOwnerThread(*table_)) {
        return;
    }
    const auto& slots = ObjectRuntimeAttorney::GetSlots(*table_);
    for (std::size_t index = 0; index < slots.size(); ++index) {
        const auto& slot = slots[index];
        if (!slot.alive || !slot.borrowed) {
            continue;
        }
        std::fprintf(
            stderr,
            "ObjectRuntime.OutstandingRegistration type=%s domain=%llu index=%u generation=%u\n",
            slot.borrowed->GetClass().name, static_cast<unsigned long long>(table_->Domain()),
            static_cast<unsigned>(index), slot.generation);
        ObjectRuntimeAttorney::Unregister(
            *table_, ObjectId{table_->Domain(), static_cast<std::uint32_t>(index), slot.generation});
    }
}
} // namespace JetEngine::ObjectRuntime
