#include "PlayComponentDispatcher.h"
#include "PlayDispatcher.h"
#include "SceneComponent.h"
#include "StaticMeshComponent.h"
#include "EngineRuntime.h"
#include <algorithm>
namespace JetEngine::GameFramework::Detail {
bool PlayComponentDispatcher::HasEnding(const PlayWorldState& w, const Record& owner) noexcept {
    const auto* links = w.components_.Owner(static_cast<std::uint32_t>(&owner - w.records_.get()));
    for (auto i = links->first; i != UINT32_MAX; i = w.components_.records_[i].nextOwner)
        if (w.components_.records_[i].phase == ComponentPhase::Ending)
            return true;
    return false;
}
std::size_t PlayComponentDispatcher::Ordered(PlayWorldState& w, Record& owner,
                                             std::array<std::uint32_t, 64>& out) {
    const auto* links = w.components_.Owner(static_cast<std::uint32_t>(&owner - w.records_.get()));
    std::size_t count = 0;
    for (auto i = links->first; i != UINT32_MAX; i = w.components_.records_[i].nextOwner)
        out[count++] = i;
    auto depth = [&](std::uint32_t i) {
        unsigned d = 0;
        auto* c = w.components_.At(i);
        while (c && c->object && !(c->flags & ComponentRoot) &&
               ObjectRuntime::ClassDescendsFrom(c->type, SceneComponent::StaticClass()) && d < 64) {
            c = w.LocateComponent(static_cast<SceneComponent&>(*c->object).parent_);
            ++d;
        }
        return d;
    };
    std::sort(out.begin(), out.begin() + count, [&](auto a, auto b) {
        auto da = depth(a), db = depth(b);
        return da == db ? w.components_.records_[a].sequence < w.components_.records_[b].sequence
                        : da < db;
    });
    return count;
}
Core::RuntimeResult PlayComponentDispatcher::Invoke(PlayWorldState& w, ComponentRecord& c,
                                                    ComponentFailureStage hook, float delta) {
    const auto stage = hook == ComponentFailureStage::Prepare  ? Stage::Prepare
                       : hook == ComponentFailureStage::Start  ? Stage::Start
                       : hook == ComponentFailureStage::Update ? Stage::Update
                       : hook == ComponentFailureStage::Stop   ? Stage::Stop
                                                               : Stage::Release;
    Invocation call(w.arena_, w.key_, stage, &EngineRuntime::SessionInput(*w.engine_),
                    stage == Stage::Stop || stage == Stage::Release);
    if (!call.Result())
        return call.Result();
    auto& owner = w.records_[c.owner];
    IssuerIdentity identity;
    identity.kind = IssuerKind::Component;
    identity.owner = owner.id;
    identity.component = c.id;
    identity.ownerHint = c.owner;
    identity.componentHint = static_cast<std::uint32_t>(&c - w.components_.records_.get());
    CallbackIssuer issuer(w.arena_, identity);
    LevelCeiling ceiling(w.arena_, w.key_, w.levelKeys_[owner.level.index],
                         w.streaming_ && (!w.native_->IsLevelPublished(owner.level) ||
                                          stage == Stage::Stop || stage == Stage::Release));
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    try {
        switch (hook) {
        case ComponentFailureStage::Prepare:
            c.flags |= ComponentPrepareEntered;
            result = c.object->OnPrepare();
            break;
        case ComponentFailureStage::Start:
            c.flags |= ComponentStartAttempted;
            result = c.object->OnStart();
            break;
        case ComponentFailureStage::Update:
            result = c.object->OnUpdate(delta);
            break;
        case ComponentFailureStage::Stop:
            c.flags |= ComponentStopAttempted;
            result = c.object->OnStop(c.reason);
            break;
        case ComponentFailureStage::Release:
            c.flags |= ComponentReleaseAttempted;
            result = c.object->OnRelease();
            break;
        default:
            break;
        }
    } catch (...) {
        result = Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                              "Play.Component.Hook", "Component callback threw.");
    }
    w.RememberComponent(w.ComponentReference(identity.componentHint), hook, result);
    return result;
}
Core::RuntimeResult PlayComponentDispatcher::Prepare(PlayWorldState& w, Record& owner) {
    std::array<std::uint32_t, 64> order{};
    const auto count = Ordered(w, owner, order);
    for (std::size_t j = 0; j < count; ++j) {
        auto& c = w.components_.records_[order[j]];
        if (c.phase != ComponentPhase::Pending || (c.flags & ComponentPendingPreparation) ||
            c.due > owner.due)
            continue;
        auto result = PrepareOne(w, c);
        if (!result)
            return result;
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayComponentDispatcher::PrepareOne(PlayWorldState& w, ComponentRecord& c) {
    if (!(c.flags & ComponentRoot) &&
        ObjectRuntime::ClassDescendsFrom(c.type, SceneComponent::StaticClass())) {
        auto& s = static_cast<SceneComponent&>(*c.object);
        auto* parent = w.LocateComponent(s.parent_);
        auto result = Core::RuntimeResult::Success();
        try {
            if (!parent || !parent->entity.IsValid() || parent->phase == ComponentPhase::Ending ||
                parent->phase == ComponentPhase::Retiring)
                result = PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                                 "Play.Component.Parent");
            else {
                c.entity = w.native_->CreateEntity(w.records_[c.owner].level);
                if (!c.entity.IsValid() || !w.native_->SetParent(c.entity, parent->entity) ||
                    !w.native_->SetLocalTransform(c.entity, s.local_))
                    result = PlayAccessArena::Result(Core::RuntimeResultCode::GameFailure,
                                                     "Play.Component.Entity");
            }
        } catch (...) {
            result = PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                             "Play.Component.Entity");
        }
        if (!result) {
            w.RememberComponent(
                w.ComponentReference(static_cast<std::uint32_t>(&c - w.components_.records_.get())),
                ComponentFailureStage::Prepare, result);
            return result;
        }
    }
    auto result = w.PrepareAdapter(c);
    if (!result) {
        w.RememberComponent(
            w.ComponentReference(static_cast<std::uint32_t>(&c - w.components_.records_.get())),
            ComponentFailureStage::Visual, result);
        return result;
    }
    result = Invoke(w, c, ComponentFailureStage::Prepare);
    if (!result)
        return result;
    c.flags &= static_cast<std::uint16_t>(~ComponentPendingPreparation);
    if (c.phase != ComponentPhase::Ending)
        c.phase = ComponentPhase::Prepared;
    return result;
}
Core::RuntimeResult PlayComponentDispatcher::Dynamic(PlayWorldState& w) {
    const auto cohort = w.components_.Cohort();
    const auto owners = w.orderCount_;
    // Owner callbacks and this pass may append work. Only members already in
    // the boundary snapshot can Prepare/Start, including on a zero-delta tick.
    for (std::uint32_t i = 0; i < owners; ++i) {
        auto& owner = w.records_[w.order_[i]];
        if (owner.phase != RecordPhase::Ready ||
            (w.streaming_ && !w.native_->IsLevelPublished(owner.level)))
            continue;
        std::array<std::uint32_t, 64> order{};
        const auto count = Ordered(w, owner, order);
        for (std::size_t j = 0; j < count; ++j) {
            auto& c = w.components_.records_[order[j]];
            if (owner.phase != RecordPhase::Ready)
                break;
            if (c.phase != ComponentPhase::Pending || c.sequence > cohort.sequence ||
                c.due > cohort.boundary || !(c.flags & ComponentPendingPreparation))
                continue;
            auto result = PrepareOne(w, c);
            if (!result) {
                if (result.Stage() == "Play.Dispatch.Epoch")
                    return result;
                Fail(w, c, PlayEndReason::PrepareFailed);
            }
        }
        for (std::size_t j = 0; j < count; ++j) {
            auto& c = w.components_.records_[order[j]];
            if (owner.phase != RecordPhase::Ready)
                break;
            if (c.phase != ComponentPhase::Prepared || c.sequence > cohort.sequence ||
                c.due > cohort.boundary || (c.flags & ComponentStartAttempted))
                continue;
            auto result = Invoke(w, c, ComponentFailureStage::Start);
            if (!result) {
                if (result.Stage() == "Play.Dispatch.Epoch")
                    return result;
                Fail(w, c, PlayEndReason::StartFailed);
            } else {
                c.flags |= ComponentStarted;
                if (c.phase != ComponentPhase::Ending)
                    c.phase = ComponentPhase::Ready;
            }
        }
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayComponentDispatcher::Start(PlayWorldState& w, Record& owner) {
    std::array<std::uint32_t, 64> order{};
    const auto count = Ordered(w, owner, order);
    for (std::size_t j = 0; j < count; ++j) {
        auto& c = w.components_.records_[order[j]];
        if (c.phase != ComponentPhase::Prepared || (c.flags & ComponentStartAttempted))
            continue;
        auto result = Invoke(w, c, ComponentFailureStage::Start);
        if (!result)
            return result;
        c.flags |= ComponentStarted;
        if (c.phase != ComponentPhase::Ending)
            c.phase = ComponentPhase::Ready;
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayComponentDispatcher::Update(PlayWorldState& w, Record& owner, float delta) {
    const auto* links = w.components_.Owner(static_cast<std::uint32_t>(&owner - w.records_.get()));
    const auto last = links->last;
    for (auto i = links->first; i != UINT32_MAX;) {
        auto& c = w.components_.records_[i];
        const auto next = c.nextOwner;
        if (owner.phase != RecordPhase::Ready)
            break;
        if (c.phase == ComponentPhase::Ready && (c.flags & ComponentUpdate) &&
            c.sequence <= w.components_.Cohort().sequence) {
            auto r = Invoke(w, c, ComponentFailureStage::Update, delta);
            if (!r) {
                if (r.Stage() == "Play.Dispatch.Epoch")
                    return r;
                Fail(w, c, PlayEndReason::UpdateFailed);
            }
        }
        if (i == last)
            break;
        i = next;
    }
    return Core::RuntimeResult::Success();
}
void PlayComponentDispatcher::Fail(PlayWorldState& w, ComponentRecord& c,
                                   PlayEndReason reason) noexcept {
    auto& owner = w.records_[c.owner];
    if (c.flags & ComponentRoot) {
        PlayDispatcher::End(w, owner, reason);
        return;
    }
    // Dynamic Prepare/Start failures affect the new member. A running scene
    // failure also ends all admitted descendants, including later-cohort work.
    // This uses the finite owner list, without consuming normal command slots.
    if (reason == PlayEndReason::UpdateFailed &&
        ObjectRuntime::ClassDescendsFrom(c.type, SceneComponent::StaticClass())) {
        const auto target =
            w.ComponentReference(static_cast<std::uint32_t>(&c - w.components_.records_.get()));
        const auto* links = w.components_.Owner(c.owner);
        for (auto i = links->first; i != UINT32_MAX; i = w.components_.records_[i].nextOwner) {
            auto& child = w.components_.records_[i];
            if (!child.object ||
                !ObjectRuntime::ClassDescendsFrom(child.type, SceneComponent::StaticClass()))
                continue;
            auto parent = static_cast<SceneComponent&>(*child.object).parent_;
            for (unsigned depth = 0; parent.IsValid() && depth < 64; ++depth) {
                if (parent == target) {
                    End(w, child, reason);
                    break;
                }
                const auto* p = w.LocateComponent(parent);
                if (!p || !p->object || (p->flags & ComponentRoot) ||
                    !ObjectRuntime::ClassDescendsFrom(p->type, SceneComponent::StaticClass()))
                    break;
                parent = static_cast<SceneComponent&>(*p->object).parent_;
            }
        }
    }
    End(w, c, reason);
}
void PlayComponentDispatcher::End(PlayWorldState& w, ComponentRecord& c,
                                  PlayEndReason reason) noexcept {
    if (c.phase == ComponentPhase::Retiring)
        return;
    if (c.phase != ComponentPhase::Ending)
        w.SnapshotScene(c);
    c.phase = ComponentPhase::Ending;
    if (c.reason == PlayEndReason::None)
        c.reason = reason;
    if (w.camera_.Object() == c.id)
        w.camera_ = {};
    if (c.entity.IsValid() &&
        ObjectRuntime::ClassDescendsFrom(c.type, StaticMeshComponent::StaticClass()))
        (void)w.native_->SetDrawable(c.entity, false);
    w.ReleaseMeshSelection(c);
    c.flags &= static_cast<std::uint16_t>(
        ~(ComponentUpdate | ComponentDesiredUpdate | ComponentPendingPreparation));
    if (c.object)
        c.object->ending_ = c.reason;
    auto& mutation =
        w.components_.mutations_[static_cast<std::uint32_t>(&c - w.components_.records_.get())];
    if (mutation.retained && mutation.state == ComponentOperationState::Queued) {
        mutation.state = ComponentOperationState::Cancelled;
        mutation.code = Core::RuntimeResultCode::Cancelled;
    }
    // A queued parent identity is inert; cancel now, before native detach/reap
    // can erase it. This never changes the child's current attachment.
    for (std::uint32_t i = 0; i < w.components_.orderCount_; ++i) {
        const auto index = w.components_.order_[i];
        auto& pending = w.components_.mutations_[index];
        const auto& child = w.components_.records_[index];
        if (child.owner == c.owner && child.ownerGeneration == c.ownerGeneration &&
            pending.retained && pending.state == ComponentOperationState::Queued &&
            pending.parent == c.id) {
            pending.state = ComponentOperationState::Cancelled;
            pending.code = Core::RuntimeResultCode::Cancelled;
        }
    }
}
void PlayComponentDispatcher::End(PlayWorldState& w, Record& owner, PlayEndReason reason) noexcept {
    auto* links = w.components_.Owner(static_cast<std::uint32_t>(&owner - w.records_.get()));
    for (auto i = links->first; i != UINT32_MAX; i = w.components_.records_[i].nextOwner) {
        auto& c = w.components_.records_[i];
        if (c.phase == ComponentPhase::Retiring)
            continue;
        End(w, c, reason);
    }
}
Core::RuntimeResult PlayComponentDispatcher::Stop(PlayWorldState& w, Record& owner,
                                                  bool& attempted) {
    std::array<std::uint32_t, 64> order{};
    const auto count = Ordered(w, owner, order);
    for (auto j = count; j > 0; --j) {
        auto& c = w.components_.records_[order[j - 1]];
        if (c.phase == ComponentPhase::Ending && (c.flags & ComponentStarted) &&
            !(c.flags & ComponentStopAttempted)) {
            auto r = Invoke(w, c, ComponentFailureStage::Stop);
            if (!(c.flags & ComponentStopAttempted))
                return r;
            attempted = true;
        }
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayComponentDispatcher::Release(PlayWorldState& w, Record& owner) {
    std::array<std::uint32_t, 64> order{};
    const auto count = Ordered(w, owner, order);
    for (auto j = count; j > 0; --j) {
        auto& c = w.components_.records_[order[j - 1]];
        if (c.phase == ComponentPhase::Ending && (c.flags & ComponentPrepareEntered) &&
            !(c.flags & ComponentReleaseAttempted)) {
            auto r = Invoke(w, c, ComponentFailureStage::Release);
            if (!(c.flags & ComponentReleaseAttempted))
                return r;
        }
    }
    return Core::RuntimeResult::Success();
}
}
