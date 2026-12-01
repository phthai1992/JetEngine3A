#include "LevelTransitionQueue.h"
#include <chrono>
#include <cstdio>
#include <algorithm>
namespace JetEngine::EngineRuntime {
namespace {
Core::RuntimeResult Reject(Core::RuntimeResultCode code) {
    return Core::RuntimeResult::Failure(code, "Level.Request", "Level intent rejected.",
                                        Core::RuntimeResultSeverity::Recoverable);
}
bool Same(ContentOperationId a, ContentOperationId b) {
    return a.domain == b.domain && a.world == b.world && a.slot == b.slot &&
           a.generation == b.generation && a.attempt == b.attempt;
}
std::uint64_t Clock() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}
}
void LevelTransitionQueue::Record(int index, const char* event) {
    if (!diagnostics_ || index < 0 || index >= 64)
        return;
    const auto& op = operations[index];
    const auto id = op.operation;
    char text[512]{};
    std::snprintf(
        text, sizeof(text),
        "event=%s;domain=%llu;world=%llu;slot=%u;generation=%u;attempt=%llu;target=%u;actual=%u;state=%u;code=%u;elapsedUs=%llu;stage=%.48s;kind=%u;asset=%s",
        event, static_cast<unsigned long long>(id.domain),
        static_cast<unsigned long long>(id.world), id.slot, id.generation,
        static_cast<unsigned long long>(id.attempt), unsigned(op.target), unsigned(op.actual),
        unsigned(op.state), unsigned(op.code),
        static_cast<unsigned long long>(Clock() - started_[index]), op.stage.data(),
        unsigned(op.kind), Asset::ToString(op.asset).c_str());
    diagnostics_->Record("Content.Operation", text);
}
void LevelTransitionQueue::Checkpoint(ContentOperationId id, const char* event) {
    for (int i = 0; i < 64; ++i)
        if (Same(operations[i].operation, id)) {
            Record(i, event);
            break;
        }
}
void LevelTransitionQueue::ResetSessionHistory(std::uint64_t domain) {
    if (domain_ == domain)
        return;
    operations = {};
    started_ = {};
    history_ = 0;
    domain_ = domain;
}
void LevelTransitionQueue::Reset(std::uint64_t domain, std::uint64_t world,
                                 const InitialLevelSet& set,
                                 const std::array<World::LevelId, 16>& groups, bool dynamic) {
    // Caller has acknowledged member/native/CPU/preparation drain. Keep inert
    // terminal observations; only a new session resets the bounded ledger.
    DiscardStaged();
    for (int i = 0; i < 64; ++i)
        if (Pending(i) && operations[i].operation.world) {
            if (operations[i].operation.slot < 16)
                slots[operations[i].operation.slot].actual = LevelActualState::Unloaded;
            Finish(i, ContentOperationState::Cancelled, Core::RuntimeResultCode::Cancelled,
                   "World.Reset");
        }
    ResetSessionHistory(domain);
    world_ = world;
    declarations = set;
    slots = {};
    cursor_ = 0;
    stagedCount_ = 0;
    dynamic_ = dynamic;
    nextRank_ = set.count ? set.count : 1;
    for (std::uint32_t i = 0; i < set.count; ++i) {
        slots[i].rank = i;
        slots[i].instance = groups[i];
        if (groups[i].IsValid()) {
            slots[i].actual = LevelActualState::Active;
            slots[i].target = LevelTarget::Active;
        }
    }
}
Core::RuntimeResult LevelTransitionQueue::RequestAsset(Asset::AssetId asset, LevelTarget target,
                                                       LevelRequestReceipt& out, bool staged) {
    if (!dynamic_)
        return Reject(Core::RuntimeResultCode::Unsupported);
    if (!asset.IsValid() || (target != LevelTarget::Active && target != LevelTarget::Loaded &&
                             target != LevelTarget::Unloaded))
        return Reject(Core::RuntimeResultCode::InvalidArgument);
    for (unsigned i = 0; i < declarations.count; ++i)
        if (declarations.levels[i].asset == asset)
            return staged ? StageRequest(i, target, out) : Request(i, target, out);
    if (target == LevelTarget::Unloaded) {
        out = {{}, LevelRequestDisposition::AlreadyAtTarget};
        return Core::RuntimeResult::Success();
    }
    if (!domain_ || !world_ || nextRank_ == UINT64_MAX)
        return Reject(Core::RuntimeResultCode::CapacityExceeded);
    unsigned index = 16;
    for (unsigned i = 1; i < 16; ++i) {
        const auto& s = slots[i];
        if (!declarations.levels[i].asset.IsValid() && s.generation != UINT32_MAX &&
            !s.instance.IsValid() && !s.scope.IsValid() && !s.preparation.IsValid() && !s.closing &&
            !s.cancelling && !Pending(s.desired) && s.running < 0) {
            index = i;
            break;
        }
    }
    if (index == 16)
        return Reject(Core::RuntimeResultCode::CapacityExceeded);
    const auto previous = slots[index];
    const auto oldCount = declarations.count;
    declarations.levels[index] = {};
    declarations.levels[index].asset = asset;
    declarations.count = std::max(declarations.count, index + 1);
    slots[index].rank = nextRank_++;
    auto result = staged ? StageRequest(index, target, out) : Request(index, target, out);
    if (!result) {
        slots[index] = previous;
        declarations.levels[index] = {};
        declarations.count = oldCount;
        --nextRank_;
    }
    return result;
}
Core::RuntimeResult LevelTransitionQueue::StatusAsset(Asset::AssetId asset,
                                                      LevelOperationStatus& out) const {
    if (!dynamic_)
        return Reject(Core::RuntimeResultCode::Unsupported);
    if (!asset.IsValid())
        return Reject(Core::RuntimeResultCode::InvalidArgument);
    for (unsigned i = 0; i < declarations.count; ++i)
        if (declarations.levels[i].asset == asset)
            return Status(i, out);
    LevelOperationStatus value;
    value.asset = asset;
    value.state = ContentOperationState::Succeeded;
    out = value;
    return Core::RuntimeResult::Success();
}
void LevelTransitionQueue::ReclaimDrained() {
    if (!dynamic_)
        return;
    for (unsigned i = 1; i < declarations.count; ++i) {
        auto& s = slots[i];
        if (!declarations.levels[i].asset.IsValid() || !s.generation ||
            (s.actual != LevelActualState::Unloaded && s.actual != LevelActualState::Failed) ||
            s.instance.IsValid() || s.scope.IsValid() || s.preparation.IsValid() || s.closing ||
            s.cancelling || s.running >= 0 || Pending(s.desired))
            continue;
        bool staged = false;
        for (unsigned n = 0; n < stagedCount_; ++n)
            if (Pending(staged_[n]) && operations[staged_[n]].operation.slot == i)
                staged = true;
        if (staged)
            continue;
        const auto generation = s.generation;
        s = {};
        s.generation = generation;
        declarations.levels[i] = {};
    }
}
bool LevelTransitionQueue::Pending(int i) const noexcept {
    return i >= 0 && i < 64 && operations[i].operation.IsValid() &&
           (operations[i].state == ContentOperationState::Queued ||
            operations[i].state == ContentOperationState::Running);
}
int LevelTransitionQueue::Reserve() {
    for (unsigned n = 0; n < 64; ++n) {
        auto i = (history_ + n) % 64;
        if (!Pending(int(i))) {
            for (auto& s : slots)
                if (s.desired == int(i))
                    s.desired = -1;
            history_ = (i + 1) % 64;
            started_[i] = Clock();
            return int(i);
        }
    }
    return -1;
}
Core::RuntimeResult LevelTransitionQueue::WorldRequest(LevelRequestReceipt& out,
                                                       ContentOperationKind kind,
                                                       Asset::AssetId asset) {
    if (!domain_ || next_ == UINT64_MAX)
        return Reject(Core::RuntimeResultCode::CapacityExceeded);
    auto i = Reserve();
    if (i < 0)
        return Reject(Core::RuntimeResultCode::CapacityExceeded);
    operations[i] = {};
    operations[i].operation = {domain_, 0, next_++, UINT32_MAX, 1};
    operations[i].target = LevelTarget::Active;
    operations[i].kind = kind;
    operations[i].asset = asset;
    out = {operations[i].operation, LevelRequestDisposition::Accepted};
    Record(i, "World.Accepted");
    return Core::RuntimeResult::Success();
}
void LevelTransitionQueue::WorldResult(ContentOperationId id, ContentOperationState state,
                                       Core::RuntimeResultCode code, std::string_view stage) {
    for (auto& op : operations)
        if (Same(op.operation, id)) {
            if (!Pending(int(&op - operations.data())))
                return;
            auto previous = op.state;
            op.state = state;
            op.code = code;
            op.stage = {};
            std::copy_n(stage.data(), std::min(stage.size(), op.stage.size() - 1), op.stage.data());
            op.elapsedMicroseconds = Clock() - started_[&op - operations.data()];
            op.actual = state == ContentOperationState::Succeeded ? LevelActualState::Active
                        : state == ContentOperationState::Failed  ? LevelActualState::Failed
                                                                  : LevelActualState::Loading;
            if (previous != state)
                Record(int(&op - operations.data()), "World.Outcome");
            break;
        }
}
void LevelTransitionQueue::Adopt(int index) {
    auto& s = slots[operations[index].operation.slot];
    if (s.desired != s.running && Pending(s.desired))
        Finish(s.desired, ContentOperationState::Cancelled, Core::RuntimeResultCode::Cancelled);
    s.target = operations[index].target;
    s.desired = index;
}
Core::RuntimeResult LevelTransitionQueue::StageRequest(std::uint32_t slot, LevelTarget target,
                                                       LevelRequestReceipt& out) {
    if (slot >= declarations.count)
        return Reject(Core::RuntimeResultCode::NotFound);
    if (slot == 0 && target == LevelTarget::Unloaded)
        return Reject(Core::RuntimeResultCode::InvalidTransition);
    if (target != LevelTarget::Active && target != LevelTarget::Unloaded &&
        target != LevelTarget::Loaded)
        return Reject(Core::RuntimeResultCode::InvalidArgument);
    if (target == LevelTarget::Loaded &&
        (slots[slot].closing || slots[slot].actual == LevelActualState::Unloading))
        return Reject(Core::RuntimeResultCode::InvalidTransition);
    bool staged = false;
    for (unsigned n = stagedCount_; n > 0; --n) {
        const auto& op = operations[staged_[n - 1]];
        if (op.operation.slot == slot) {
            staged = true;
            if (target == LevelTarget::Loaded && op.target == LevelTarget::Unloaded)
                return Reject(Core::RuntimeResultCode::InvalidTransition);
            if (op.target == target ||
                (target == LevelTarget::Loaded && op.target == LevelTarget::Active)) {
                out = {op.operation, LevelRequestDisposition::Coalesced};
                return Core::RuntimeResult::Success();
            }
            break;
        }
    }
    if (!staged) {
        const auto& s = slots[slot];
        if (target == LevelTarget::Loaded &&
            (s.closing || s.actual == LevelActualState::Unloading ||
             (Pending(s.desired) && s.target == LevelTarget::Unloaded)))
            return Reject(Core::RuntimeResultCode::InvalidTransition);
        if (Pending(s.desired) && (operations[s.desired].target == target ||
                                   (target == LevelTarget::Loaded &&
                                    operations[s.desired].target == LevelTarget::Active))) {
            out = {operations[s.desired].operation, LevelRequestDisposition::Coalesced};
            return Core::RuntimeResult::Success();
        }
        if (!Pending(s.desired) &&
            (((target == LevelTarget::Active || target == LevelTarget::Loaded) &&
              s.actual == LevelActualState::Active) ||
             (target == LevelTarget::Loaded && s.actual == LevelActualState::Loaded) ||
             (target == LevelTarget::Unloaded && s.actual == LevelActualState::Unloaded))) {
            out = {{}, LevelRequestDisposition::AlreadyAtTarget};
            return Core::RuntimeResult::Success();
        }
    }
    auto& s = slots[slot];
    if (stagedCount_ == 64 || !domain_ || !world_ || next_ == UINT64_MAX ||
        s.generation == UINT32_MAX)
        return Reject(Core::RuntimeResultCode::CapacityExceeded);
    auto i = Reserve();
    if (i < 0)
        return Reject(Core::RuntimeResultCode::CapacityExceeded);
    auto& op = operations[i];
    op = {};
    op.operation = {domain_, world_, next_++, slot, ++s.generation};
    op.target = target;
    op.actual = s.actual;
    op.asset = declarations.levels[slot].asset;
    op.kind = target == LevelTarget::Active   ? ContentOperationKind::LoadStreamLevel
              : target == LevelTarget::Loaded ? ContentOperationKind::PreloadStreamLevel
                                              : ContentOperationKind::UnloadStreamLevel;
    staged_[stagedCount_++] = i;
    out = {op.operation, LevelRequestDisposition::Accepted};
    return Core::RuntimeResult::Success();
}
void LevelTransitionQueue::CommitStaged() {
    for (unsigned i = 0; i < stagedCount_; ++i)
        Adopt(staged_[i]);
    stagedCount_ = 0;
}
void LevelTransitionQueue::DiscardStaged() {
    for (unsigned i = 0; i < stagedCount_; ++i)
        Finish(staged_[i], ContentOperationState::Cancelled, Core::RuntimeResultCode::Cancelled);
    stagedCount_ = 0;
}
Core::RuntimeResult LevelTransitionQueue::Request(std::uint32_t slot, LevelTarget target,
                                                  LevelRequestReceipt& out) {
    if (slot >= declarations.count)
        return Reject(Core::RuntimeResultCode::NotFound);
    if (slot == 0 && target == LevelTarget::Unloaded)
        return Reject(Core::RuntimeResultCode::InvalidTransition);
    if (target != LevelTarget::Active && target != LevelTarget::Unloaded &&
        target != LevelTarget::Loaded)
        return Reject(Core::RuntimeResultCode::InvalidArgument);
    auto& s = slots[slot];
    if (target == LevelTarget::Loaded &&
        (s.closing || s.actual == LevelActualState::Unloading ||
         (Pending(s.desired) && s.target == LevelTarget::Unloaded)))
        return Reject(Core::RuntimeResultCode::InvalidTransition);
    if (Pending(s.desired) &&
        (operations[s.desired].target == target ||
         (target == LevelTarget::Loaded && operations[s.desired].target == LevelTarget::Active))) {
        out = {operations[s.desired].operation, LevelRequestDisposition::Coalesced};
        return Core::RuntimeResult::Success();
    }
    if (!Pending(s.desired) &&
        (((target == LevelTarget::Active || target == LevelTarget::Loaded) &&
          s.actual == LevelActualState::Active) ||
         (target == LevelTarget::Loaded && s.actual == LevelActualState::Loaded) ||
         (target == LevelTarget::Unloaded && s.actual == LevelActualState::Unloaded))) {
        out = {{}, LevelRequestDisposition::AlreadyAtTarget};
        return Core::RuntimeResult::Success();
    }
    if (!domain_ || !world_ || next_ == UINT64_MAX || s.generation == UINT32_MAX)
        return Reject(Core::RuntimeResultCode::CapacityExceeded);
    int chosen = Reserve();
    if (chosen < 0)
        return Reject(Core::RuntimeResultCode::CapacityExceeded);
    // Reserve history before replacing intent. An executing revision is retained
    // until its provider and scope have acknowledged cancellation/release.
    if (s.desired != s.running && Pending(s.desired))
        Finish(s.desired, ContentOperationState::Cancelled, Core::RuntimeResultCode::Cancelled);
    for (auto& old : slots)
        if (old.desired == chosen)
            old.desired = -1;
    auto& status = operations[chosen];
    status = {};
    status.operation = {domain_, world_, next_++, slot, ++s.generation};
    status.target = target;
    status.actual = s.actual;
    s.target = target;
    status.asset = declarations.levels[slot].asset;
    status.kind = target == LevelTarget::Active   ? ContentOperationKind::LoadStreamLevel
                  : target == LevelTarget::Loaded ? ContentOperationKind::PreloadStreamLevel
                                                  : ContentOperationKind::UnloadStreamLevel;
    s.desired = chosen;
    history_ = (chosen + 1) % 64;
    out = {status.operation, LevelRequestDisposition::Accepted};
    Record(chosen, "Level.Accepted");
    return Core::RuntimeResult::Success();
}
void LevelTransitionQueue::Finish(int index, ContentOperationState state,
                                  Core::RuntimeResultCode code, std::string_view stage) {
    if (!Pending(index))
        return;
    auto& op = operations[index];
    if (op.operation.world == world_ && op.operation.slot < 16) {
        auto& slot = slots[op.operation.slot];
        op.actual = slot.actual;
        if (slot.desired == index)
            slot.lastCode = code;
    }
    op.state = state;
    op.code = code;
    op.stage = {};
    std::copy_n(stage.data(), std::min(stage.size(), op.stage.size() - 1), op.stage.data());
    op.elapsedMicroseconds = Clock() - started_[index];
    Record(index, "Level.Outcome");
}
Core::RuntimeResult LevelTransitionQueue::Status(ContentOperationId id,
                                                 LevelOperationStatus& out) const {
    if (!id.IsValid())
        return Reject(Core::RuntimeResultCode::InvalidArgument);
    for (const auto& op : operations)
        if (Same(op.operation, id)) {
            out = op;
            if (id.world == world_ && id.world && id.slot < declarations.count &&
                Pending(int(&op - operations.data())))
                out.actual = slots[id.slot].actual;
            return Core::RuntimeResult::Success();
        }
    return Reject(Core::RuntimeResultCode::NotFound);
}
Core::RuntimeResult LevelTransitionQueue::Status(std::uint32_t slot,
                                                 LevelOperationStatus& out) const {
    if (slot >= declarations.count)
        return Reject(Core::RuntimeResultCode::NotFound);
    const auto& s = slots[slot];
    LevelOperationStatus value;
    value.asset = declarations.levels[slot].asset;
    value.state = s.actual == LevelActualState::Failed ? ContentOperationState::Failed
                                                       : ContentOperationState::Succeeded;
    value.code = s.lastCode;
    if (s.desired >= 0)
        value = operations[s.desired];
    value.actual = s.actual;
    value.target = s.target;
    out = value;
    return Core::RuntimeResult::Success();
}
std::uint32_t LevelTransitionQueue::Next() noexcept {
    auto i = cursor_;
    cursor_ = declarations.count ? (cursor_ + 1) % declarations.count : 0;
    return i;
}
}
