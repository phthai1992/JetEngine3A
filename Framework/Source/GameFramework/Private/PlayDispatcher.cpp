#include "PlayDispatcher.h"
#include "PlayInternalAccess.h"
#include "PlayComponentDispatcher.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
namespace JetEngine::GameFramework::Detail {
namespace {
void Capture(FailureSummary& target, const Core::RuntimeResult& result, Hook hook,
             const PlayWorldState*, const AccessKey& key, std::uint64_t session,
             const Record* record) {
    if (target.present) {
        if (target.additional != UINT64_MAX)
            ++target.additional;
        return;
    }
    target.present = true;
    target.code = result.Code();
    target.severity = result.Severity();
    target.hook = hook;
    target.session = session;
    target.world = key.world;
    target.worldGeneration = key.worldGeneration;
    if (record) {
        target.object = record->id;
        target.type = record->type;
        target.reason = record->reason;
    }
    const auto label = std::min<std::size_t>(48, result.Stage().size()),
               message = std::min<std::size_t>(192, result.Message().size());
    std::copy_n(result.Stage().data(), label, target.stage.data());
    std::copy_n(result.Message().data(), message, target.message.data());
    target.truncated = label != result.Stage().size() || message != result.Message().size();
}
}
Core::RuntimeResult PlayDispatcher::FailureResult(const FailureSummary& failure) {
    return failure.present ? Core::RuntimeResult::Failure(failure.code, failure.stage.data(),
                                                          failure.message.data(), failure.severity)
                           : Core::RuntimeResult::Success();
}
void PlayDispatcher::SaveSummary(FailureSummary& target, const Core::RuntimeResult& result,
                                 Hook hook, const PlayWorldState& world, const Record* record) {
    Capture(target, result, hook, &world, world.key_, world.session_, record);
}
void PlayDispatcher::Remember(PlayWorldState& world, const Core::RuntimeResult& result, Hook hook,
                              Record* record) {
    if (result)
        return;
    FailureSummary current;
    SaveSummary(current, result, hook, world, record);
    Capture(world.failure_, result, hook, &world, world.key_, world.session_, record);
    if (record)
        Capture(record->failure, result, hook, &world, world.key_, world.session_, record);
    if (hook == Hook::Stop || hook == Hook::Release || hook == Hook::Closing)
        Capture(world.cleanupFailure_, result, hook, &world, world.key_, world.session_, record);
    const char* events[] = {"Configure", "Setup",   "Prepare", "Start",   "Frame",
                            "Update",    "Closing", "Stop",    "Release", "Shutdown"};
    const char* reasons[] = {
        "None",          "Removed",     "LevelChanged", "SessionEnded",  "StartupFailed",
        "PrepareFailed", "StartFailed", "UpdateFailed", "LevelUnloaded", "LevelActivationFailed"};
    const char* type = current.type && current.type->name ? current.type->name : "PlayGame";
    std::size_t typeLength = 0;
    while (typeLength < 33 && type[typeLength])
        ++typeLength;
    const bool truncated = current.truncated || typeLength > 32 ||
                           std::strlen(current.stage.data()) > 32 ||
                           std::strlen(current.message.data()) > 96;
    std::array<char, 512> message{};
    (void)std::snprintf(
        message.data(), message.size(),
        "event=%s;obj=%llu:%u:%u;type=%.32s;session=%llu;world=%llu:%llu;level=%u:%u;reason=%s;code=%u;extra=%llu;truncated=%u;stage=%.32s;message=%.96s",
        events[static_cast<unsigned>(hook)], static_cast<unsigned long long>(current.object.domain),
        current.object.index, current.object.generation, type,
        static_cast<unsigned long long>(current.session),
        static_cast<unsigned long long>(current.world),
        static_cast<unsigned long long>(current.worldGeneration),
        record ? record->level.index : UINT32_MAX, record ? record->level.generation : 0,
        reasons[static_cast<unsigned>(current.reason)], static_cast<unsigned>(current.code),
        static_cast<unsigned long long>(world.failure_.additional), truncated ? 1u : 0u,
        current.stage.data(), current.message.data());
    if (world.diagnostics_)
        world.diagnostics_->Record("Play.Failure", message.data());
}
void PlayDispatcher::End(PlayWorldState& world, Record& record, PlayEndReason reason) noexcept {
    if (record.phase == RecordPhase::Retiring)
        return;
    if (record.reason == PlayEndReason::None) {
        record.reason = reason;
        if (record.object)
            PlayInternalAccess::Ending(*record.object) = reason;
    }
    record.phase = RecordPhase::Ending;
    PlayComponentDispatcher::End(world, record, record.reason);
    if (record.pendingPreparation) {
        record.pendingPreparation = false;
        --world.pendingCount_;
    }
}
void PlayDispatcher::Census(const PlayWorldState& world, const char* event) noexcept {
    if (!world.diagnostics_)
        return;
    std::array<char, 512> message{};
    (void)std::snprintf(
        message.data(), message.size(),
        "event=%s;domain=%llu;session=%llu;world=%llu:%llu;objects=%u;prepare=%llu;start=%llu;update=%llu;stop=%llu;release=%llu;nativeBytes=%llu;metadataBytes=%llu",
        event, static_cast<unsigned long long>(world.key_.domain),
        static_cast<unsigned long long>(world.session_),
        static_cast<unsigned long long>(world.key_.world),
        static_cast<unsigned long long>(world.key_.worldGeneration), world.orderCount_,
        static_cast<unsigned long long>(world.hookAttempts_[0]),
        static_cast<unsigned long long>(world.hookAttempts_[1]),
        static_cast<unsigned long long>(world.hookAttempts_[2]),
        static_cast<unsigned long long>(world.hookAttempts_[3]),
        static_cast<unsigned long long>(world.hookAttempts_[4]),
        static_cast<unsigned long long>(world.nativeBytes_),
        static_cast<unsigned long long>(world.metadataBytes_));
    world.diagnostics_->Record("Play.Census", message.data());
}
Core::RuntimeResult PlayDispatcher::Invoke(PlayWorldState& world, Record& record, Hook hook,
                                           float delta) {
    Stage stage = Stage::Prepare;
    if (hook == Hook::Start)
        stage = Stage::Start;
    else if (hook == Hook::Update)
        stage = Stage::Update;
    else if (hook == Hook::Stop)
        stage = Stage::Stop;
    else if (hook == Hook::Release)
        stage = Stage::Release;
    Invocation invocation(world.arena_, world.key_, stage,
                          &EngineRuntime::SessionInput(*world.engine_),
                          hook == Hook::Stop || hook == Hook::Release);
    if (!invocation.Result())
        return invocation.Result();
    CallbackIssuer issuer(world.arena_, record.id);
    LevelCeiling ceiling(world.arena_, world.key_, world.levelKeys_[record.level.index],
                         world.streaming_ && (!world.native_->IsLevelPublished(record.level) ||
                                              hook == Hook::Stop || hook == Hook::Release));
    const unsigned counter = hook == Hook::Prepare  ? 0
                             : hook == Hook::Start  ? 1
                             : hook == Hook::Update ? 2
                             : hook == Hook::Stop   ? 3
                                                    : 4;
    if (world.hookAttempts_[counter] != UINT64_MAX)
        ++world.hookAttempts_[counter];
    try {
        switch (hook) {
        case Hook::Prepare:
            record.prepareEntered = true;
            if (record.pendingPreparation) {
                record.pendingPreparation = false;
                --world.pendingCount_;
            }
            return PlayInternalAccess::Prepare(*record.object);
        case Hook::Start:
            record.startAttempted = true;
            return PlayInternalAccess::Start(*record.object);
        case Hook::Update:
            return PlayInternalAccess::Update(*record.object, delta);
        case Hook::Stop:
            record.stopAttempted = true;
            return PlayInternalAccess::Stop(*record.object, record.reason);
        case Hook::Release:
            record.releaseAttempted = true;
            return PlayInternalAccess::Release(*record.object);
        default:
            return Core::RuntimeResult::Success();
        }
    } catch (...) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Play.ObjectHook",
                                            "Object callback threw.");
    }
}
void PlayDispatcher::Reap(PlayWorldState& world) noexcept {
    world.ReapComponents();
    std::uint32_t kept = 0;
    for (std::uint32_t i = 0; i < world.orderCount_; ++i) {
        const auto index = world.order_[i];
        auto& record = world.records_[index];
        if (record.phase == RecordPhase::Retiring && !world.objects_->Resolve(record.id) &&
            !world.components_.Owner(index)->count) {
            world.nativeBytes_ -= record.bytes;
            record = {};
        } else
            world.order_[kept++] = index;
    }
    world.orderCount_ = kept;
}
Core::RuntimeResult PlayDispatcher::Prepare(PlayWorldState& world, bool initial,
                                            World::LevelId only) {
    if (initial)
        world.cohort_ = world.nextSequence_ - 1;
    const auto count = world.orderCount_;
    for (std::uint32_t i = 0; i < count; ++i) {
        auto& record = world.records_[world.order_[i]];
        if (only.IsValid() && record.level != only)
            continue;
        if (record.phase != RecordPhase::Pending || record.sequence > world.cohort_ ||
            record.due > world.boundary_)
            continue;
        Core::RuntimeResult result = Core::RuntimeResult::Success();
        try {
            record.entity = world.native_->CreateEntity(record.level);
            if (!record.entity.IsValid() ||
                !world.native_->SetLocalTransform(record.entity, record.transform))
                result = PlayAccessArena::Result(Core::RuntimeResultCode::GameFailure,
                                                 "Play.Prepare.Entity");
            if (result)
                result = world.NotifyDomainOwnerPrepare(
                    static_cast<std::uint32_t>(&record - world.records_.get()));
        } catch (...) {
            result = PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                             "Play.Prepare.Entity");
        }
        if (result)
            result = world.Compose(record);
        if (result)
            result = PlayComponentDispatcher::Prepare(world, record);
        if (result && record.phase != RecordPhase::Ending)
            result = Invoke(world, record, Hook::Prepare);
        if (!result) {
            if (result.Stage() == "Play.Dispatch.Epoch")
                return result;
            End(world, record, PlayEndReason::PrepareFailed);
            Remember(world, result, Hook::Prepare, &record);
            if (initial)
                return result;
        } else if (record.phase != RecordPhase::Ending)
            record.phase = RecordPhase::Prepared;
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayDispatcher::Start(PlayWorldState& world, bool initial,
                                          World::LevelId only) {
    const auto count = world.orderCount_;
    for (std::uint32_t i = 0; i < count; ++i) {
        auto& record = world.records_[world.order_[i]];
        if (only.IsValid() && record.level != only)
            continue;
        if (record.phase != RecordPhase::Prepared || record.sequence > world.cohort_ ||
            record.due > world.boundary_ || record.startAttempted)
            continue;
        auto result = PlayComponentDispatcher::Start(world, record);
        if (result && record.phase != RecordPhase::Ending)
            result = Invoke(world, record, Hook::Start);
        if (!result) {
            if (result.Stage() == "Play.Dispatch.Epoch")
                return result;
            End(world, record, PlayEndReason::StartFailed);
            Remember(world, result, Hook::Start, &record);
            if (initial)
                return result;
        } else {
            record.started = record.startAttempted;
            if (record.phase != RecordPhase::Ending)
                record.phase = RecordPhase::Ready;
        }
    }
    // An initial streaming transaction still has required Ready callbacks.
    // Retain Ending members until commit or whole-population rollback so a
    // self-removal cannot Release ahead of a later required member's Stop.
    return initial && world.streaming_ ? Core::RuntimeResult::Success() : Drain(world);
}
Core::RuntimeResult PlayDispatcher::BeginFrame(PlayWorldState& world) {
    Reap(world);
    if (!AdvanceBoundary(world.boundary_, world.limits_.maxBoundarySequence))
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded, "Play.Boundary");
    world.cohort_ = world.nextSequence_ - 1;
    world.components_.Freeze(world.cohort_, world.boundary_);
    const auto count = world.commandCount_;
    world.commandCount_ = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        if (world.commands_[i].kind == WorkKind::Component) {
            auto* record = world.components_.At(world.commands_[i].record);
            if (record && (record->flags & ComponentOccupied)) {
                const auto& owner = world.records_[record->owner];
                if (((record->flags & ComponentPendingPreparation) &&
                     record->phase == ComponentPhase::Pending && record->due > world.boundary_) ||
                    (world.streaming_ && world.native_->IsLevelOpen(owner.level) &&
                     !world.native_->IsLevelPublished(owner.level))) {
                    world.commands_[world.commandCount_++] = world.commands_[i];
                    continue;
                }
                record->flags &= static_cast<std::uint16_t>(~ComponentCommandQueued);
                world.ApplySceneMutation(world.commands_[i].record);
                if (record->flags & ComponentDesiredUpdate)
                    record->flags |= ComponentUpdate;
                else
                    record->flags &= static_cast<std::uint16_t>(~ComponentUpdate);
            }
            continue;
        }
        auto& record = world.records_[world.commands_[i].record];
        record.commandQueued = false;
        if (record.occupied && record.phase != RecordPhase::Ending &&
            record.phase != RecordPhase::Retiring)
            record.update = record.desiredUpdate;
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayDispatcher::Update(PlayWorldState& world, float delta) {
    if (delta <= 0)
        return Core::RuntimeResult::Success();
    const auto count = world.orderCount_;
    for (std::uint32_t i = 0; i < count; ++i) {
        auto& record = world.records_[world.order_[i]];
        if (record.phase != RecordPhase::Ready || record.sequence > world.cohort_ ||
            (world.streaming_ && !world.native_->IsLevelPublished(record.level)))
            continue;
        auto result = record.update ? Invoke(world, record, Hook::Update, delta)
                                    : Core::RuntimeResult::Success();
        if (!result) {
            if (result.Stage() == "Play.Dispatch.Epoch")
                return result;
            End(world, record, PlayEndReason::UpdateFailed);
            Remember(world, result, Hook::Update, &record);
        }
        result = PlayComponentDispatcher::Update(world, record, delta);
        if (!result)
            return result;
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayDispatcher::Detach(PlayWorldState& world, Record& record) {
    auto components = world.DetachComponents(record);
    if (!components)
        return components;
    try {
        if (record.entity.IsValid()) {
            const auto ownerIndex = static_cast<std::uint32_t>(&record - world.records_.get());
            world.NotifyDomainOwnerDetaching(ownerIndex);
            if (world.native_->IsAlive(record.entity)) {
                if (!world.native_->DestroyEntity(record.entity))
                    return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                                   "Play.Detach");
            }
            record.entity = {};
        }
    } catch (...) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded, "Play.Detach");
    }
    if (record.object) {
        PlayInternalAccess::FinalTransform(*record.object) = record.transform;
        PlayInternalAccess::Ending(*record.object) = record.reason;
        PlayInternalAccess::FinalVisual(*record.object) = record.visualStatus;
        PlayInternalAccess::NativeReleaseReady(*record.object) = true;
        PlayInternalAccess::Owner(*record.object) = nullptr;
        record.object = nullptr;
    }
    record.phase = RecordPhase::Retiring;
    world.ReleaseRecordModelReservation(record);
    world.CancelRecordModelBatch(record);
    if (!world.closing_ && world.objects_->Resolve(record.id) &&
        !world.objects_->Destroy(record.id))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Detach.Native");
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayDispatcher::Drain(PlayWorldState& world, World::LevelId only) {
    if (!world.native_)
        return Core::RuntimeResult::Success();
    auto* slot = world.arena_.OwnedSlot(world.key_);
    if (!slot || slot->active)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition, "Play.Drain");
    std::array<unsigned, 16> ending{};
    for (unsigned i = 0; i < 16; ++i)
        ending[i] = i;
    const bool grouped = world.streaming_ && world.closing_;
    if (grouped)
        std::sort(ending.begin(), ending.end(), [&](unsigned a, unsigned b) {
            return world.closeRank_[a] > world.closeRank_[b];
        });
    const auto groups = grouped ? 16u : 1u;
    // Stop cascades can only consume the finite admitted set. All stops finish
    // before releases; attempts are latched by Invoke before author entry.
    for (std::uint32_t pass = 0; pass < world.orderCount_ + world.limits_.maxComponents + 1;
         ++pass) {
        bool pending = false;
        for (unsigned group = 0; group < groups; ++group) {
            for (std::uint32_t i = world.orderCount_; i > 0; --i) {
                auto& record = world.records_[world.order_[i - 1]];
                if (grouped && record.level.index != ending[group])
                    continue;
                if (only.IsValid() && record.level != only)
                    continue;
                if (record.phase != RecordPhase::Ending &&
                    !PlayComponentDispatcher::HasEnding(world, record))
                    continue;
                if (record.phase == RecordPhase::Ending && record.started &&
                    !record.stopAttempted) {
                    auto result = Invoke(world, record, Hook::Stop);
                    Remember(world, result, Hook::Stop, &record);
                    if (!record.stopAttempted)
                        return result;
                    pending = true;
                }
                auto components = PlayComponentDispatcher::Stop(world, record, pending);
                if (!components)
                    return components;
            }
        }
        if (!pending)
            break;
    }
    for (unsigned group = 0; group < groups; ++group) {
        for (std::uint32_t i = world.orderCount_; i > 0; --i) {
            auto& record = world.records_[world.order_[i - 1]];
            if (grouped && record.level.index != ending[group])
                continue;
            if (only.IsValid() && record.level != only)
                continue;
            if (record.phase != RecordPhase::Ending &&
                !PlayComponentDispatcher::HasEnding(world, record))
                continue;
            auto components = PlayComponentDispatcher::Release(world, record);
            if (!components)
                return components;
            if (record.phase != RecordPhase::Ending) {
                auto detached = world.DetachComponents(record);
                if (!detached)
                    return detached;
                continue;
            }
            if (record.prepareEntered && !record.releaseAttempted) {
                auto result = Invoke(world, record, Hook::Release);
                Remember(world, result, Hook::Release, &record);
                if (!record.releaseAttempted)
                    return result;
            }
            auto detached = Detach(world, record);
            if (!detached) {
                Remember(world, detached, Hook::Release, &record);
                return detached;
            }
        }
    }
    return Core::RuntimeResult::Success();
}
void PlayDispatcher::BeginLevelClose(PlayWorldState& world, World::LevelId id,
                                     PlayEndReason reason) noexcept {
    if (auto* slot = world.arena_.OwnedSlot(world.levelKeys_[id.index]))
        slot->state = ScopeState::Closing;
    world.NotifyDomainLevelClosing(id);
    for (std::uint32_t i = 0; i < world.orderCount_; ++i) {
        auto& record = world.records_[world.order_[i]];
        if (record.level == id) {
            End(world, record, reason);
        }
    }
    world.candidate_ = {};
}
EngineRuntime::GameCleanupResult PlayDispatcher::ReleaseLevel(PlayWorldState& world,
                                                              World::LevelId id) {
    Reap(world);
    for (std::uint32_t i = 0; i < world.orderCount_; ++i)
        if (world.records_[world.order_[i]].level == id)
            return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                            "Play.Level.Release"),
                    false};
    world.arena_.Release(world.levelKeys_[id.index]);
    world.levelKeys_[id.index] = {};
    return {};
}
void PlayDispatcher::BeginClose(PlayWorldState& world, PlayEndReason reason) noexcept {
    world.closing_ = true;
    Reap(world);
    if (auto* slot = world.arena_.OwnedSlot(world.key_))
        slot->state = ScopeState::Closing;
    for (std::uint32_t i = 0; i < world.orderCount_; ++i)
        End(world, world.records_[world.order_[i]], reason);
}
EngineRuntime::GameCleanupResult PlayDispatcher::Close(PlayWorldState& world,
                                                       ObjectRuntime::ObjectCloseAccess access,
                                                       PlayEndReason reason) {
    BeginClose(world, reason);
    auto result = Drain(world);
    if (!result)
        return {result, false};
    result = world.CloseComponents(access);
    if (!result)
        return {result, false};
    for (std::uint32_t i = world.orderCount_; i > 0; --i) {
        auto& record = world.records_[world.order_[i - 1]];
        world.ReleaseRecordModelReservation(record);
        world.CancelRecordModelBatch(record);
        if (world.objects_->Resolve(record.id) && !access.DestroyImmediate(record.id))
            return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                            "Play.Close.Native"),
                    false};
    }
    Reap(world);
    if (world.orderCount_)
        return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                        "Play.Close.Census"),
                false};
    auto closed = FailureResult(world.cleanupFailure_);
    world.commandCount_ = 0;
    world.pendingCount_ = 0;
    Census(world, "Closed");
    world.Unbind();
    return {closed, true};
}
}
