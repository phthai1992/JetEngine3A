#include "Host/PlayApplication.h"
#include "PlayApplication.h"
#include "PlaySessionAdapter.h"
#include <new>

namespace JetEngine::GameFramework::Detail {
Core::RuntimeResult PlayAccessArena::Result(Core::RuntimeResultCode code, const char* stage) {
    if (code == Core::RuntimeResultCode::Success)
        return Core::RuntimeResult::Success();
    const char* message = "Gameplay operation is invalid in this scope.";
    if (code == Core::RuntimeResultCode::ThreadViolation)
        message = "Gameplay requires the application owner thread.";
    else if (code == Core::RuntimeResultCode::Cancelled)
        message = "Gameplay scope or invocation has expired.";
    else if (code == Core::RuntimeResultCode::CapacityExceeded)
        message = "Gameplay capacity is exhausted.";
    return Core::RuntimeResult::Failure(code, stage, message);
}
AccessKey PlayAccessArena::Capture(AccessKey key) const noexcept {
    if (!OnOwnerThread())
        return {};
    // Never replace a captured component with a wider owner/game getter.
    if (key.issuer.kind != IssuerKind::Component) {
        auto issuer = origin_.issuer;
        for (auto* borrow = borrowed_; borrow; borrow = borrow->previous_)
            if (borrow->key_.issuer.kind == IssuerKind::Component) {
                issuer = borrow->key_.issuer;
                break;
            }
        if (issuer.kind != IssuerKind::Game)
            key.issuer = issuer;
        if (key.issuer.kind == IssuerKind::Component)
            key.epoch = CurrentEpoch(key);
    }
    return key;
}
Core::RuntimeResultCode PlayAccessArena::CheckIssuers(const AccessKey& key, const ScopeSlot& scope,
                                                      Operation op) const noexcept {
    using Code = Core::RuntimeResultCode;
    const auto stage = scope.stage == Stage::Visitor ? scope.baseStage : scope.stage;
    const bool cleanup =
        (stage == Stage::GameClosing || stage == Stage::Stop || stage == Stage::Release) &&
        (op == Operation::OwnRead || op == Operation::Inspect || op == Operation::Destroy ||
         op == Operation::Diagnostic);
    auto validate = [&](const IssuerIdentity& issuer, std::uint64_t epoch, bool captured) {
        // Owner-only legacy paths retain their existing stage rules; managers
        // additionally validate their owner/getter as before. Components always
        // validate both identities, even when obtained through an owner getter.
        if (issuer.kind == IssuerKind::Component) {
            if (!scope.active || !origin_.key.epoch || CurrentEpoch(key) != origin_.key.epoch ||
                (captured && (!epoch || epoch != CurrentEpoch(key))))
                return Code::Cancelled;
            if (!scope.provider || origin_.key.domain != key.domain ||
                origin_.key.world != key.world ||
                origin_.key.worldGeneration != key.worldGeneration ||
                !scope.provider->ValidateIssuer(issuer, cleanup))
                return Code::Cancelled;
        }
        return Code::Success;
    };
    for (const auto& captured : {true, false}) {
        auto code = validate(captured ? key.issuer : origin_.issuer,
                             captured ? key.epoch : origin_.key.epoch, captured);
        if (code != Code::Success)
            return code;
    }
    for (auto* borrow = borrowed_; borrow; borrow = borrow->previous_) {
        auto code = validate(borrow->key_.issuer, borrow->key_.epoch, true);
        if (code != Code::Success)
            return code;
    }
    return Code::Success;
}
Core::RuntimeResult PlayAccessArena::Acquire(ScopeKind kind, std::uint64_t domain,
                                             std::uint64_t world, std::uint64_t generation,
                                             AccessKey& out) {
    if (!OnOwnerThread())
        return Result(Core::RuntimeResultCode::ThreadViolation);
    std::uint64_t reserve = 8;
    if (kind == ScopeKind::World &&
        !TerminalInvocationReserve(limits_.maxObjects, limits_.maxComponents, limits_.maxLevels,
                                   reserve))
        return Result(Core::RuntimeResultCode::CapacityExceeded);
    for (std::uint32_t i = 0; i < limits_.maxScopeSlots; ++i) {
        auto& slot = slots_[i];
        if (slot.state != ScopeState::Free)
            continue;
        if (limits_.maxInvocationEpoch <= reserve ||
            slot.epoch >= limits_.maxInvocationEpoch - reserve) {
            slot.state = ScopeState::Retired;
            continue;
        }
        slot.parentSlot = UINT32_MAX;
        slot.parentGeneration = 0;
        slot.ceilingSlot = UINT32_MAX;
        slot.levelIndex = UINT32_MAX;
        slot.levelGeneration = 0;
        slot.kind = kind;
        slot.state = kind == ScopeKind::World || kind == ScopeKind::Level ? ScopeState::Opening
                                                                          : ScopeState::Open;
        slot.domain = domain;
        slot.world = world;
        slot.worldGeneration = generation;
        slot.terminalReserve = reserve;
        slot.stage = Stage::Idle;
        slot.baseStage = Stage::Idle;
        slot.active = false;
        slot.visitorDepth = 0;
        slot.session = nullptr;
        slot.provider = nullptr;
        slot.nativeWorld = nullptr;
        slot.input = nullptr;
        slot.retireOnRelease = false;
        AccessKey key;
        key.arena = this;
        key.slot = i;
        key.generation = slot.generation;
        key.domain = domain;
        key.world = world;
        key.worldGeneration = generation;
        out = key;
        return Core::RuntimeResult::Success();
    }
    return Result(Core::RuntimeResultCode::CapacityExceeded);
}
Core::RuntimeResult PlayAccessArena::AcquireLevel(const AccessKey& parent, std::uint32_t level,
                                                  std::uint32_t generation, AccessKey& out) {
    if (!OnOwnerThread())
        return Result(Core::RuntimeResultCode::ThreadViolation);
    auto* p = OwnedSlot(parent);
    if (!p || p->kind != ScopeKind::World || p->domain != parent.domain ||
        p->world != parent.world || p->worldGeneration != parent.worldGeneration ||
        p->state == ScopeState::Closing || level >= limits_.maxLevels || !generation)
        return Result(Core::RuntimeResultCode::InvalidArgument, "Play.LevelScope");
    // Three cleanup invocations per admitted Level are prepaid in the World's
    // checked R. Do not charge them again on each acquire/recycle.
    for (const auto& s : slots_)
        if (s.kind == ScopeKind::Level && s.parentSlot == parent.slot &&
            s.parentGeneration == parent.generation && s.levelIndex == level)
            return Result(Core::RuntimeResultCode::InvalidArgument, "Play.LevelScope");
    AccessKey key;
    auto result =
        Acquire(ScopeKind::Level, parent.domain, parent.world, parent.worldGeneration, key);
    if (!result)
        return result;
    auto* child = OwnedSlot(key);
    child->parentSlot = parent.slot;
    child->parentGeneration = parent.generation;
    child->levelIndex = level;
    child->levelGeneration = generation;
    child->provider = p->provider;
    child->session = p->session;
    child->nativeWorld = p->nativeWorld;
    out = key;
    return Core::RuntimeResult::Success();
}
std::uint64_t PlayAccessArena::CurrentEpoch(const AccessKey& key) const noexcept {
    if (!OnOwnerThread() || key.arena != this || key.slot >= limits_.maxScopeSlots)
        return 0;
    const auto& s = slots_[key.slot];
    if (s.generation != key.generation)
        return 0;
    if (s.kind == ScopeKind::Level && !s.active && s.parentSlot < limits_.maxScopeSlots) {
        const auto& p = slots_[s.parentSlot];
        return p.generation == s.parentGeneration ? p.epoch : 0;
    }
    return s.epoch;
}
ScopeSlot* PlayAccessArena::OwnedSlot(const AccessKey& key) noexcept {
    if (!OnOwnerThread() || key.arena != this || key.slot >= limits_.maxScopeSlots)
        return nullptr;
    auto& slot = slots_[key.slot];
    if (slot.generation != key.generation || slot.state == ScopeState::Free ||
        slot.state == ScopeState::Retired)
        return nullptr;
    return &slot;
}
void PlayAccessArena::Release(const AccessKey& key) noexcept {
    auto* slot = OwnedSlot(key);
    if (!slot)
        return;
    if (slot->kind == ScopeKind::World) {
        for (std::uint32_t i = 0; i < limits_.maxScopeSlots; ++i)
            if (slots_[i].kind == ScopeKind::Level && slots_[i].parentSlot == key.slot &&
                slots_[i].parentGeneration == key.generation) {
                AccessKey child = key;
                child.slot = i;
                child.generation = slots_[i].generation;
                Release(child);
            }
    }
    if (slot->kind == ScopeKind::Level && slot->parentSlot < limits_.maxScopeSlots) {
        auto& p = slots_[slot->parentSlot];
        if (p.generation == slot->parentGeneration && p.ceilingSlot == key.slot)
            p.ceilingSlot = UINT32_MAX;
    }
    slot->parentSlot = UINT32_MAX;
    slot->parentGeneration = 0;
    slot->ceilingSlot = UINT32_MAX;
    // Clear all borrows before invalidating/recycling the generation. Epochs
    // remain monotonic across slot kinds and complete session resets.
    slot->session = nullptr;
    slot->provider = nullptr;
    slot->nativeWorld = nullptr;
    slot->input = nullptr;
    slot->active = false;
    slot->stage = Stage::Idle;
    slot->baseStage = Stage::Idle;
    slot->domain = 0;
    slot->world = 0;
    slot->worldGeneration = 0;
    slot->kind = ScopeKind::Free;
    if (slot->retireOnRelease || slot->generation >= limits_.maxScopeGeneration)
        slot->state = ScopeState::Retired;
    else {
        ++slot->generation;
        slot->state = ScopeState::Free;
    }
}
Core::RuntimeResultCode PlayAccessArena::CheckCode(const AccessKey& key, Operation op,
                                                   ScopeSlot** out) const noexcept {
    using Code = Core::RuntimeResultCode;
    if (key.arena != this || key.slot == UINT32_MAX)
        return Code::InvalidArgument;
    if (!OnOwnerThread())
        return Code::ThreadViolation; // immutable owner before any slot read
    if (key.slot >= limits_.maxScopeSlots)
        return Code::Cancelled;
    auto& slot = slots_[key.slot];
    if (slot.generation != key.generation || slot.state == ScopeState::Free ||
        slot.state == ScopeState::Retired || slot.domain != key.domain || slot.world != key.world ||
        slot.worldGeneration != key.worldGeneration)
        return Code::Cancelled;
    if (!key.domain)
        return Code::InvalidArgument;
    if (slot.kind == ScopeKind::Level && slot.state == ScopeState::Closing && !key.cleanup &&
        op != Operation::OwnRead && op != Operation::Diagnostic)
        return Code::Cancelled;
    ScopeSlot* invocation = &slot;
    if (slot.kind == ScopeKind::Level) {
        if (slot.parentSlot >= limits_.maxScopeSlots)
            return Code::Cancelled;
        auto& parent = slots_[slot.parentSlot];
        if (parent.kind != ScopeKind::World || parent.generation != slot.parentGeneration ||
            parent.state == ScopeState::Free || parent.state == ScopeState::Retired ||
            parent.domain != slot.domain || parent.world != slot.world ||
            parent.worldGeneration != slot.worldGeneration)
            return Code::Cancelled;
        if (parent.state == ScopeState::Closing && !key.cleanup)
            return Code::Cancelled;
        if (parent.stage == Stage::NativeConstruction || parent.stage == Stage::NativeBinding ||
            parent.stage == Stage::NativeRelease)
            return Code::InvalidTransition;
        if (parent.ceilingSlot != UINT32_MAX && parent.ceilingSlot != key.slot)
            return Code::InvalidTransition;
        if (!slot.active)
            invocation = &parent;
    }
    if (slot.kind == ScopeKind::World && slot.ceilingSlot != UINT32_MAX &&
        op != Operation::Diagnostic && op != Operation::OwnRead && op != Operation::RequestLevel)
        return Code::InvalidTransition;

    const bool borrowed = op == Operation::Borrow || op == Operation::Input ||
                          op == Operation::Register || op == Operation::Compose;
    if (borrowed && (!invocation->active || !key.epoch || key.epoch != invocation->epoch))
        return Code::Cancelled;
    const auto stage =
        invocation->stage == Stage::Visitor ? invocation->baseStage : invocation->stage;
    bool allowed = false;
    switch (stage) {
    case Stage::Configure:
        allowed = op == Operation::Register || op == Operation::Diagnostic;
        break;
    case Stage::Compose:
        allowed = op == Operation::Compose;
        break;
    case Stage::LevelSetup:
    case Stage::Prepare:
    case Stage::Start:
    case Stage::GameFrame:
    case Stage::Update:
        allowed = op != Operation::Register && op != Operation::Compose;
        break;
    case Stage::GameClosing:
    case Stage::Stop:
        allowed = op == Operation::Inspect || op == Operation::Destroy ||
                  op == Operation::OwnRead || op == Operation::Diagnostic;
        break;
    case Stage::Release:
        allowed = op == Operation::OwnRead || op == Operation::Diagnostic;
        break;
    case Stage::SessionShutdown:
        allowed = op == Operation::Diagnostic;
        break;
    default:
        break;
    }
    if (!allowed)
        return Code::InvalidTransition;
    if (slot.state == ScopeState::Closing && stage != Stage::GameClosing && stage != Stage::Stop &&
        stage != Stage::Release && op != Operation::OwnRead && op != Operation::Diagnostic)
        return Code::InvalidTransition;
    if (slot.kind == ScopeKind::Session && op != Operation::Register &&
        op != Operation::Diagnostic && op != Operation::RequestLevel)
        return Code::InvalidTransition;
    if (key.cleanup) {
        if (!invocation->active || key.epoch != invocation->epoch)
            return Code::Cancelled;
        if (op != Operation::Inspect && op != Operation::Destroy && op != Operation::OwnRead &&
            op != Operation::Diagnostic)
            return Code::InvalidTransition;
    }
    const auto issuerCode = CheckIssuers(key, *invocation, op);
    if (issuerCode != Code::Success)
        return issuerCode;
    if (out)
        *out = slot.kind == ScopeKind::Level && !slot.active ? invocation : &slot;
    return Code::Success;
}
Core::RuntimeResultCode PlayAccessArena::CheckManagerEpoch(const AccessKey& key,
                                                           ScopeSlot** out) const noexcept {
    using Code = Core::RuntimeResultCode;
    if (key.arena != this || key.slot == UINT32_MAX || !key.domain || !key.generation || !key.epoch)
        return Code::InvalidArgument;
    if (!OnOwnerThread())
        return Code::ThreadViolation;
    if (key.slot >= limits_.maxScopeSlots)
        return Code::Cancelled;
    auto& slot = slots_[key.slot];
    if (slot.generation != key.generation || slot.domain != key.domain || slot.world != key.world ||
        slot.worldGeneration != key.worldGeneration || slot.state == ScopeState::Free ||
        slot.state == ScopeState::Retired || !slot.active || slot.epoch != key.epoch)
        return Code::Cancelled;
    const auto& active = origin_.key;
    if (active.arena != this || active.slot != key.slot || active.generation != key.generation ||
        active.domain != key.domain || active.epoch != key.epoch)
        return Code::Cancelled;
    auto issuerCode = CheckIssuers(key, slot, Operation::RequestLevel);
    if (issuerCode != Code::Success)
        return issuerCode;
    if (out)
        *out = &slot;
    return Code::Success;
}
bool PlayAccessArena::IsOpen(const AccessKey& key) const noexcept {
    if (key.arena != this || !OnOwnerThread() || key.slot >= limits_.maxScopeSlots)
        return false;
    const auto& slot = slots_[key.slot];
    if (slot.generation != key.generation ||
        (slot.kind != ScopeKind::World && slot.kind != ScopeKind::Level) || !key.domain ||
        slot.domain != key.domain || slot.world != key.world ||
        slot.worldGeneration != key.worldGeneration ||
        (slot.state != ScopeState::Open && slot.state != ScopeState::Opening))
        return false;
    if (slot.kind == ScopeKind::Level) {
        if (slot.parentSlot >= limits_.maxScopeSlots)
            return false;
        const auto& p = slots_[slot.parentSlot];
        if (p.generation != slot.parentGeneration || p.kind != ScopeKind::World ||
            p.state == ScopeState::Free || p.state == ScopeState::Retired ||
            p.state == ScopeState::Closing)
            return false;
    }
    if (key.cleanup && (!slot.active || key.epoch != slot.epoch))
        return false;
    const auto& invocation =
        slot.kind == ScopeKind::Level && !slot.active ? slots_[slot.parentSlot] : slot;
    if (CheckIssuers(key, invocation, Operation::Inspect) != Core::RuntimeResultCode::Success)
        return false;
    return slot.stage != Stage::NativeConstruction && slot.stage != Stage::NativeBinding &&
           slot.stage != Stage::Release && slot.stage != Stage::NativeRelease &&
           slot.stage != Stage::SessionShutdown;
}
Core::RuntimeResult PlayAccessArena::Enter(const AccessKey& key, Stage stage,
                                           const Application::InputSnapshot* input, bool terminal) {
    if (!OnOwnerThread())
        return Result(Core::RuntimeResultCode::ThreadViolation);
    auto* slot = OwnedSlot(key);
    if (!slot)
        return Result(Core::RuntimeResultCode::Cancelled);
    if (slot->active)
        return Result(Core::RuntimeResultCode::InvalidTransition, "Play.Dispatch.Nested");
    if (slot->epoch >= limits_.maxInvocationEpoch ||
        (!terminal && (slot->terminalReserve >= limits_.maxInvocationEpoch ||
                       slot->epoch >= limits_.maxInvocationEpoch - slot->terminalReserve))) {
        slot->retireOnRelease = true;
        return Result(Core::RuntimeResultCode::CapacityExceeded, "Play.Dispatch.Epoch");
    }
    if (slot->kind == ScopeKind::Level && slot->parentSlot < limits_.maxScopeSlots &&
        (slot->state == ScopeState::Opening || slot->state == ScopeState::Closing))
        slots_[slot->parentSlot].ceilingSlot = key.slot;
    ++slot->epoch;
    slot->stage = stage;
    slot->baseStage = stage;
    slot->active = true;
    slot->input = stage == Stage::LevelSetup || stage == Stage::Prepare || stage == Stage::Start ||
                          stage == Stage::GameFrame || stage == Stage::Update
                      ? input
                      : nullptr;
    return Core::RuntimeResult::Success();
}
void PlayAccessArena::Leave(const AccessKey& key) noexcept {
    auto* slot = OwnedSlot(key);
    if (!slot)
        return;
    if (slot->kind == ScopeKind::Level && slot->parentSlot < limits_.maxScopeSlots &&
        slots_[slot->parentSlot].ceilingSlot == key.slot)
        slots_[slot->parentSlot].ceilingSlot = UINT32_MAX;
    slot->input = nullptr;
    slot->active = false;
    slot->stage = Stage::Idle;
    slot->baseStage = Stage::Idle;
    slot->visitorDepth = 0;
}
// Private root borrow, released only after checked provider close (or idle
// provisional unwind). It prevents multiple providers aliasing the same pool.
class ContentSessionLease final : public IPlayLevelContentSession {
public:
    ContentSessionLease(Core::Owned<IPlayLevelContentSession> inner, bool& leased)
        : inner_(std::move(inner)), leased_(leased) {
        leased_ = true;
    }
    ~ContentSessionLease() override {
        inner_.reset();
        leased_ = false;
    }
    Core::RuntimeResult Configure(PlayTypeRegistry& t) override {
        return inner_->Configure(t);
    }
    Core::RuntimeResult PrepareStartup(Asset::AssetId id, Asset::AssetAccess a,
                                       EngineRuntime::LevelOperationStatus& s) override {
        return inner_->PrepareStartup(id, a, s);
    }
    std::string_view WorldName() const noexcept override {
        return inner_->WorldName();
    }
    EngineRuntime::InitialLevelSet InitialLevels() const noexcept override {
        return inner_->InitialLevels();
    }
    Core::RuntimeResult Populate(std::uint32_t slot, PlayLevel level,
                                 PlayViewpoint& camera) override {
        return inner_->Populate(slot, level, camera);
    }
    Core::RuntimeResult PopulateWithViewSelection(std::uint32_t s, PlayLevel l,
                                                  StartupViewSelection& v) override {
        return inner_->PopulateWithViewSelection(s, l, v);
    }
    Core::RuntimeResult ComposeObject(PlayLevel l, PlayObjectRef o, ComponentBuilder& b) override {
        return inner_->ComposeObject(l, o, b);
    }
    Core::RuntimeResult
    CompositionRequirements(std::uint32_t s,
                            GameFramework::CompositionRequirements& r) const override {
        return inner_->CompositionRequirements(s, r);
    }
    void ReleaseStartup() noexcept override {
        inner_->ReleaseStartup();
    }
    Core::RuntimeResult PrepareWorld(const PlayContentAttempt& a, Asset::AssetAccess access,
                                     EngineRuntime::LevelOperationStatus& s) override {
        return inner_->PrepareWorld(a, access, s);
    }
    EngineRuntime::GameCleanupResult FinishWorld(EngineRuntime::ContentOperationId id,
                                                 bool committed) override {
        return inner_->FinishWorld(id, committed);
    }
    Core::RuntimeResult PrepareOpening(const EngineRuntime::ContentOpeningRequest& r,
                                       Asset::AssetAccess a,
                                       EngineRuntime::LevelOperationStatus& s) override {
        return inner_->PrepareOpening(r, a, s);
    }
    EngineRuntime::GameCleanupResult FinishOpening(const EngineRuntime::ContentOpeningRequest& r,
                                                   bool committed) override {
        return inner_->FinishOpening(r, committed);
    }
    Core::RuntimeResult HoldLevel(std::uint32_t slot, Asset::AssetAccess a) override {
        return inner_->HoldLevel(slot, a);
    }
    void ReleaseResident(std::uint32_t slot) noexcept override {
        inner_->ReleaseResident(slot);
    }
    EngineRuntime::ContentMemoryStatistics ContentMemory() const noexcept override {
        return inner_->ContentMemory();
    }
    Core::RuntimeResult Prepare(const PlayContentAttempt& a, Asset::AssetAccess access) override {
        return inner_->Prepare(a, access);
    }
    Core::RuntimeResult PrepareLevel(const PlayContentAttempt& a, Asset::AssetAccess access,
                                     EngineRuntime::LevelOperationStatus& s) override {
        return inner_->PrepareLevel(a, access, s);
    }
    EngineRuntime::GameCleanupResult ReleaseLevel(EngineRuntime::ContentOperationId id) override {
        return inner_->ReleaseLevel(id);
    }
    Core::RuntimeResult PopulationRequirements(std::uint32_t slot, std::uint32_t& count,
                                               std::size_t& bytes) const override {
        return inner_->PopulationRequirements(slot, count, bytes);
    }
    Core::RuntimeResult Cancel(EngineRuntime::ContentOperationId id) override {
        return inner_->Cancel(id);
    }
    Core::RuntimeResult DescribePreparedModels(std::uint32_t s, std::uint32_t& c) const override {
        return inner_->DescribePreparedModels(s, c);
    }
    Core::RuntimeResult FindPreparedModel(std::uint32_t s, Asset::AssetId id,
                                          GameFramework::PreparedModelInfo& out) const override {
        return inner_->FindPreparedModel(s, id, out);
    }
    Core::RuntimeResult
    DescribePreparedModelAt(std::uint32_t s, std::uint32_t i,
                            GameFramework::PreparedModelInfo& out) const override {
        return inner_->DescribePreparedModelAt(s, i, out);
    }
    Core::RuntimeResult ReservePreparedModelBatch(std::uint32_t s, std::uint32_t i,
                                                  const GameFramework::PlayModelDesc& d,
                                                  GameFramework::CompositionRequirements& r,
                                                  std::uint64_t& id) override {
        return inner_->ReservePreparedModelBatch(s, i, d, r, id);
    }
    Core::RuntimeResult
    ComposePreparedModelNode(std::uint64_t id, std::uint32_t n, GameFramework::ModelNodeKey& k,
                             std::int32_t& p, Math::Transform& t, bool& m, bool& v,
                             GameFramework::PlayMeshSectionsSettings& s) const override {
        return inner_->ComposePreparedModelNode(id, n, k, p, t, m, v, s);
    }
    Core::RuntimeResult FinishPreparedModelBatch(std::uint64_t id) override {
        return inner_->FinishPreparedModelBatch(id);
    }
    Core::RuntimeResult CancelPreparedModelBatch(std::uint64_t id) override {
        return inner_->CancelPreparedModelBatch(id);
    }
    Core::RuntimeResult
    DescribePreparedSectionedMesh(std::uint32_t s, Asset::AssetId id,
                                  GameFramework::PlayMeshSectionsSettings& out) const override {
        return inner_->DescribePreparedSectionedMesh(s, id, out);
    }
    PlayModelObjectFactory DefaultModelObject() const noexcept override {
        return inner_->DefaultModelObject();
    }
    EngineRuntime::GameCleanupResult CloseChecked() override {
        return inner_->CloseChecked();
    }

private:
    Core::Owned<IPlayLevelContentSession> inner_;
    bool& leased_;
};
Core::RuntimeResult PlayApplication::Create(EngineRuntime::GameInstancePtr& out) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation,
                                       "Play.Application.Create");
    if (PlaySessionAdapter::RequestedBytes(arena_.Limits()) > arena_.Limits().metadataBytes)
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                       "Play.Application.Metadata");
    if (contentFactory_ && providerLeased_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                       "Play.ContentPool.Leased");
    std::size_t contentMetadata = 0;
    if (contentFactory_) {
        const auto base = PlaySessionAdapter::RequestedBytes(arena_.Limits());
        MetadataLayout layout;
        layout.Add(1, base, alignof(std::max_align_t));
        layout.Array<PlayApplication>(1);
        layout.Array<ContentSessionLease>(1);
        layout.Add(1, contentFactory_->MetadataBytes(), alignof(std::max_align_t));
        if (layout.Bytes() > arena_.Limits().metadataBytes)
            return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                           "Play.Content.Metadata");
        contentMetadata = layout.Bytes() - base;
    }
    AccessKey session;
    auto lease = arena_.Acquire(ScopeKind::Session, 0, 0, 0, session);
    if (!lease)
        return lease;
    try {
        Core::Owned<IPlayLevelContentSession> provider;
        if (contentFactory_) {
            auto created =
                contentFactory_->CreateSession({planPool_.get(), 4 * 1024 * 1024}, provider);
            if (!created) {
                arena_.Release(session);
                return created;
            }
            if (!provider) {
                arena_.Release(session);
                return PlayAccessArena::Result(Core::RuntimeResultCode::GameFailure,
                                               "Play.ContentFactory.Null");
            }
            provider = std::make_unique<ContentSessionLease>(std::move(provider), providerLeased_);
        }
        auto game = factory_();
        if (!game) {
            arena_.Release(session);
            return PlayAccessArena::Result(Core::RuntimeResultCode::GameFailure,
                                           "Play.GameFactory.Null");
        }
        auto adapter =
            std::make_unique<PlaySessionAdapter>(arena_, session, std::move(game), arena_.Limits(),
                                                 std::move(provider), boot_, contentMetadata);
        out = std::move(adapter);
        return Core::RuntimeResult::Success();
    } catch (const std::bad_alloc&) {
        arena_.Release(session);
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                       "Play.Application.Create");
    } catch (...) {
        arena_.Release(session);
        return PlayAccessArena::Result(Core::RuntimeResultCode::GameFailure,
                                       "Play.GameFactory.Throw");
    }
}
}
namespace JetEngine::GameFramework {
Core::RuntimeResult CreatePlayApplication(PlayGameFactory factory, const PlayLimits& limits,
                                          Core::Owned<EngineRuntime::IGameInstanceSource>& out) {
    std::uint64_t reserve = 0;
    if (!factory || limits.maxObjects > 2048 || limits.maxPendingPreparations > 2048 ||
        limits.maxCommands > 4096 || limits.maxComponents > 8192 ||
        limits.maxComponentsPerOwner > 64 || limits.maxLevels > 16 || limits.maxTypes > 128 ||
        limits.maxVisualTuples > 64 || !limits.maxScopeSlots || limits.maxScopeSlots > 64 ||
        limits.metadataBytes > 4 * 1024 * 1024 || limits.nativeObjectBytes > 8 * 1024 * 1024 ||
        limits.maxObjectBytes > 64 * 1024 || !limits.maxScopeGeneration ||
        !limits.maxCreationSequence || !limits.maxBoundarySequence ||
        !limits.maxOperationSequence ||
        !Detail::TerminalInvocationReserve(limits.maxObjects, limits.maxComponents,
                                           limits.maxLevels, reserve) ||
        limits.maxInvocationEpoch <= reserve)
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                               "Play.Application.Limits");
    try {
        auto source = std::make_unique<Detail::PlayApplication>(factory, limits);
        out = std::move(source);
        return Core::RuntimeResult::Success();
    } catch (const std::bad_alloc&) {
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                               "Play.Application.Allocate");
    }
}
}

namespace JetEngine::GameFramework {
Core::RuntimeResult CreatePlayApplication(PlayGameFactory factory, const PlayLimits& limits,
                                          Core::Owned<IPlayLevelContentFactory> content,
                                          EngineRuntime::SourceBootOptions boot,
                                          Core::Owned<EngineRuntime::IGameInstanceSource>& out) {
    // Reuse the canonical limits gate before allocating the larger source pool.
    Core::Owned<EngineRuntime::IGameInstanceSource> checked;
    auto result = CreatePlayApplication(factory, limits, checked);
    if (!result)
        return result;
    if (!content || !boot.HasValidRoot())
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                               "Play.ContentFactory");
    try {
        auto next =
            std::make_unique<Detail::PlayApplication>(factory, limits, std::move(content), boot);
        out = std::move(next);
        return Core::RuntimeResult::Success();
    } catch (const std::bad_alloc&) {
        return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                               "Play.ContentPool");
    }
}
}
