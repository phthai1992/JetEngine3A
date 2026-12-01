#include "ObjectTable.h"
#include <cstdio>

namespace JetEngine::ObjectRuntime {
ObjectApplyScope::ObjectApplyScope(ObjectTable& table, bool close) noexcept : table_(&table) {
    if (!table.OnOwnerThread() || table.safePointDepth_ != 0 || table.nextEpoch_ == 0) {
        return;
    }
    epoch_ = table.nextEpoch_;
    table.nextEpoch_ = epoch_ == UINT64_MAX ? 0 : epoch_ + 1;
    table.activeEpoch_ = epoch_;
    table.safePointDepth_ = 1;
    table.closeAccessActive_ = close;
}
ObjectApplyScope::~ObjectApplyScope() {
    if (!epoch_) {
        return;
    }
    table_->closeAccessActive_ = false;
    table_->activeEpoch_ = 0;
    table_->safePointDepth_ = 0;
}
ObjectCloseAccess ObjectApplyScope::CloseAccess() const noexcept {
    return epoch_ && table_->OnOwnerThread() && table_->closeAccessActive_
               ? ObjectCloseAccess(*table_, epoch_)
               : ObjectCloseAccess{};
}
void ObjectApplyScope::ExpireCloseAccess() noexcept {
    if (epoch_ && table_->OnOwnerThread()) {
        table_->closeAccessActive_ = false;
    }
}
bool ObjectCloseAccess::IsActive() const noexcept {
    return table_ && table_->OnOwnerThread() && epoch_ != 0 && table_->activeEpoch_ == epoch_ &&
           table_->closeAccessActive_;
}
bool ObjectCloseAccess::DestroyImmediate(ObjectId id) const {
    return IsActive() && table_->DestroyImmediate(id);
}
bool ObjectControl::FlushPendingDestroy() const {
    if (!table_->OnOwnerThread()) {
        return false;
    }
    if (table_->SafePointOpen()) {
        table_->FlushPendingDestroy();
        return true;
    }
    auto scope = OpenApplyScope();
    if (!scope.IsActive()) {
        return false;
    }
    table_->FlushPendingDestroy();
    return true;
}
void ObjectControl::BeginShutdown() const noexcept {
    if (table_->OnOwnerThread()) {
        table_->shuttingDown_ = true;
    }
}
void ObjectControl::DestroyAll() const {
    if (!table_->OnOwnerThread()) {
        return;
    }
    for (std::size_t index = 0; index < table_->slots_.size(); ++index) {
        const auto& slot = table_->slots_[index];
        if (slot.alive && slot.owned) {
            table_->Destroy(
                ObjectId{table_->domain_, static_cast<std::uint32_t>(index), slot.generation});
        }
    }
    (void)FlushPendingDestroy();
}
std::size_t ObjectControl::RegisteredCount() const noexcept {
    if (!table_->OnOwnerThread()) {
        return 0;
    }
    std::size_t count = 0;
    for (const auto& slot : table_->slots_) {
        if (slot.alive && slot.borrowed) {
            ++count;
        }
    }
    return count;
}
void ObjectControl::CloseRegistrations() const {
    if (!table_->OnOwnerThread()) {
        return;
    }
    for (std::size_t index = 0; index < table_->slots_.size(); ++index) {
        const auto& slot = table_->slots_[index];
        if (!slot.alive || !slot.borrowed) {
            continue;
        }
        std::fprintf(
            stderr,
            "ObjectRuntime.OutstandingRegistration type=%s domain=%llu index=%u generation=%u\n",
            slot.borrowed->GetClass().name, static_cast<unsigned long long>(table_->domain_),
            static_cast<unsigned>(index), slot.generation);
        table_->Unregister(
            ObjectId{table_->domain_, static_cast<std::uint32_t>(index), slot.generation});
    }
}
} // namespace JetEngine::ObjectRuntime
