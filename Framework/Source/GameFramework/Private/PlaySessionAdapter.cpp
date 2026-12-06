#include "PlaySessionAdapter.h"
#include "CameraDomain.h"
#include "LightDomain.h"
#include "PlayDispatcher.h"
#include "PlayComponentDispatcher.h"
#include "PlayInternalAccess.h"
#include "SkyLightDomain.h"
#include "StaticMeshDomain.h"
#include "ClassRegistry.h"
#include "SceneComponent.h"
#include "StaticMeshComponent.h"
#include "CameraComponent.h"
#include "DirectionalLightComponent.h"
#include "PointLightComponent.h"
#include "SpotLightComponent.h"
#include "SkyLightComponent.h"
#include "EngineRuntime.h"
#include "FrameTime.h"
#include <cmath>
#include <cstring>
#include <algorithm>
#include <cstdio>

namespace JetEngine::GameFramework::Detail {
namespace {
Core::RuntimeResult Bounded(const Core::RuntimeResult& value) {
    return value ? Core::RuntimeResult::Success()
                 : Core::RuntimeResult::Failure(value.Code(), value.Stage().substr(0, 48),
                                                value.Message().substr(0, 192), value.Severity());
}
Core::RuntimeResult Recoverable(const Core::RuntimeResult& value) {
    return value ? Core::RuntimeResult::Success()
                 : Core::RuntimeResult::Failure(value.Code(), value.Stage().substr(0, 48),
                                                value.Message().substr(0, 192),
                                                Core::RuntimeResultSeverity::Recoverable);
}
bool AddRequirements(const CompositionRequirements& r, const PlayLimits& limits,
                     std::uint32_t& owners, std::uint32_t& components, std::size_t& bytes) {
    if (owners > limits.maxObjects || r.owners > limits.maxObjects - owners ||
        components > limits.maxComponents || r.owners > limits.maxComponents - components ||
        r.components > limits.maxComponents - components - r.owners)
        return false;
    const auto roots = std::size_t(r.owners) * sizeof(SceneComponent);
    for (auto amount : {r.ownerBytes, r.componentBytes, roots}) {
        if (bytes > limits.nativeObjectBytes || amount > limits.nativeObjectBytes - bytes)
            return false;
        bytes += amount;
    }
    owners += r.owners;
    components += r.owners + r.components;
    return true;
}
}
PlaySessionAdapter::PlaySessionAdapter(PlayAccessArena& arena, AccessKey key,
                                       Core::Owned<PlayGame> game, const PlayLimits& limits,
                                       Core::Owned<IPlayLevelContentSession> content,
                                       EngineRuntime::SourceBootOptions boot,
                                       std::size_t contentMetadata)
    : arena_(arena), sessionKey_(key), world_(arena, limits), game_(std::move(game)),
      content_(std::move(content)), boot_(boot) {
    world_.adapter_ = this;
    baseMetadata_ = RequestedBytes(limits) + contentMetadata;
    world_.metadataBytes_ = baseMetadata_;
    world_.streaming_ = bool(content_);
    game_->owner_ = this;
    if (auto* slot = arena_.OwnedSlot(sessionKey_))
        slot->session = this;
}
PlaySessionAdapter::~PlaySessionAdapter() {
    if (world_.native_ || providerCloseRetained_)
        std::terminate();
    if (game_)
        game_->owner_ = nullptr;
    if (!sessionReleased_)
        arena_.Release(sessionKey_);
}
Core::RuntimeResult PlayWorldState::Initialize(const EngineRuntime::GameInstanceContext& context) {
    engine_ = &context.engine;
    objects_ = EngineRuntime::SessionObjects(context.engine);
    diagnostics_ = context.diagnostics;
    visualStatus_ = context.visualStatus;
    meshSelections_ = context.meshSelections;
    content_ = context.startupContent;
    session_ = context.sessionGeneration;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayWorldState::Bind(World::World& world, Asset::AssetAccess assets) {
    if (native_ || orderCount_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    auto* sessionSlot = arena_.OwnedSlot(adapter_->sessionKey_);
    if (!sessionSlot)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    auto result = arena_.Acquire(ScopeKind::World, sessionSlot->domain, world.Id().Value(),
                                 world.Generation(), key_);
    if (!result)
        return result;
    native_ = &world;
    assets_ = assets;
    levelAssets_ = {};
    boundary_ = 0;
    hookAttempts_ = {};
    ready_ = false;
    closing_ = false;
    closingHookAttempted_ = false;
    failure_ = {};
    cleanupFailure_ = {};
    componentFailure_ = {};
    componentCleanupFailure_ = {};
    auto* slot = arena_.OwnedSlot(key_);
    slot->session = adapter_;
    slot->provider = this;
    slot->nativeWorld = &world;
    levelKeys_ = {};
    closeRank_ = {};
    BindDomains();
    return Core::RuntimeResult::Success();
}
void PlayWorldState::Unbind() noexcept {
    UnbindDomains();
    if (records_) {
        for (std::uint32_t i = 0; i < limits_.maxObjects; ++i)
            if (records_[i].occupied) {
                ReleaseRecordModelReservation(records_[i]);
                CancelRecordModelBatch(records_[i]);
            }
    }
    reservedModelComponents_ = 0;
    reservedModelBytes_ = 0;
    inModelComposition_ = false;
    inCreateModel_ = false;
    arena_.Release(key_);
    levelKeys_ = {};
    key_ = {};
    native_ = nullptr;
    assets_ = {};
    levelAssets_ = {};
    ready_ = false;
    closing_ = false;
}
PlayWorld PlayWorldState::IssuedView() const noexcept {
    PlayWorld result;
    if (!arena_.OnOwnerThread() || !native_)
        return result;
    auto* slot = arena_.OwnedSlot(key_);
    if (!slot || !slot->active)
        return result;
    const auto stage = slot->stage == Stage::Visitor ? slot->baseStage : slot->stage;
    switch (stage) {
    case Stage::LevelSetup:
    case Stage::Prepare:
    case Stage::Start:
    case Stage::GameFrame:
    case Stage::Update:
        PlayInternalAccess::Key(result) = arena_.Capture(key_);
        return result;
    case Stage::GameClosing:
    case Stage::Stop:
        PlayInternalAccess::Key(result) = arena_.Capture(key_);
        PlayInternalAccess::Key(result).cleanup = true;
        PlayInternalAccess::Key(result).epoch = slot->epoch;
        return result;
    default:
        return result;
    }
}
Core::RuntimeResult PlayWorldState::RegisterType(const ObjectRuntime::ClassInfo& info,
                                                 bool component) {
    const auto& base = component ? PlayComponent::StaticClass() : PlayObject::StaticClass();
    if (!info.name || !*info.name ||
        info.size < (component ? sizeof(PlayComponent) : sizeof(PlayObject)) ||
        (component && &info == &base) || !ObjectRuntime::ClassDescendsFrom(&info, base))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Register");
    for (std::uint32_t i = 0; i < typeCount_; ++i) {
        if (types_[i] == &info)
            return Core::RuntimeResult::Success();
        if (std::strcmp(types_[i]->name, info.name) == 0)
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Register");
    }
    for (std::uint32_t i = 0; i < builtInTypeCount_; ++i) {
        if (builtInTypes_[i] == &info)
            return Core::RuntimeResult::Success();
        if (std::strcmp(builtInTypes_[i]->name, info.name) == 0)
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Register");
    }
    if (typeCount_ == limits_.maxTypes)
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded, "Play.Register");
    try {
        if (!EngineRuntime::SessionClasses(*engine_).Register(info))
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Register");
    } catch (...) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded, "Play.Register");
    }
    types_[typeCount_++] = &info;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult
PlayWorldState::RegisterBuiltInComponentType(const ObjectRuntime::ClassInfo& info) {
    const auto& base = PlayComponent::StaticClass();
    if (!info.name || !*info.name || info.size < sizeof(PlayComponent) || &info == &base ||
        !ObjectRuntime::ClassDescendsFrom(&info, base))
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Register");
    for (std::uint32_t i = 0; i < typeCount_; ++i) {
        if (types_[i] == &info)
            return Core::RuntimeResult::Success();
        if (std::strcmp(types_[i]->name, info.name) == 0)
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Register");
    }
    for (std::uint32_t i = 0; i < builtInTypeCount_; ++i) {
        if (builtInTypes_[i] == &info)
            return Core::RuntimeResult::Success();
        if (std::strcmp(builtInTypes_[i]->name, info.name) == 0)
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Register");
    }
    if (builtInTypeCount_ == builtInTypes_.size())
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded, "Play.Register");
    try {
        if (!EngineRuntime::SessionClasses(*engine_).Register(info))
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Register");
    } catch (...) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded, "Play.Register");
    }
    builtInTypes_[builtInTypeCount_++] = &info;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlaySessionAdapter::OnInit(const EngineRuntime::GameInstanceContext& context) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if (!context.objectDomain)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    auto* slot = arena_.OwnedSlot(sessionKey_);
    if (!slot)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled);
    slot->domain = context.objectDomain;
    sessionKey_.domain = context.objectDomain;
    (void)world_.Initialize(context);
    (void)world_.RegisterDomain(
        kStaticMeshDomainSlot,
        std::unique_ptr<IComponentDomain>(new (std::nothrow) StaticMeshDomain()));
    (void)world_.RegisterDomain(
        kCameraDomainSlot,
        std::unique_ptr<IComponentDomain>(new (std::nothrow) CameraDomain()));
    (void)world_.RegisterDomain(
        kLightDomainSlot,
        std::unique_ptr<IComponentDomain>(new (std::nothrow) LightDomain()));
    (void)world_.RegisterDomain(
        kSkyLightDomainSlot,
        std::unique_ptr<IComponentDomain>(new (std::nothrow) SkyLightDomain()));
    entered_ = true;
    auto result = Invoke(sessionKey_, Stage::Configure, [&] {
        PlayTypeRegistry types;
        types.key_ = sessionKey_;
        types.key_.epoch = slot->epoch;
        auto configured = game_->OnConfigure(types);
        if (configured && content_)
            configured = content_->Configure(types);
        // Built-in root metadata consumes the same shared type allowance.
        if (configured)
            configured = world_.RegisterType(SceneComponent::StaticClass(), true);
        if (configured) {
            const ObjectRuntime::ClassInfo* builtIns[] = {
                &StaticMeshComponent::StaticClass(),
                &CameraComponent::StaticClass(),
                &DirectionalLightComponent::StaticClass(),
                &PointLightComponent::StaticClass(),
                &SpotLightComponent::StaticClass(),
                &SkyLightComponent::StaticClass(),
            };
            for (const auto* info : builtIns) {
                configured = world_.RegisterBuiltInComponentType(*info);
                if (!configured)
                    break;
            }
        }
        return configured;
    });
    if (!result) {
        (void)OnShutdown();
        return result;
    }
    return Core::RuntimeResult::Success();
}
EngineRuntime::ViewpointDesc PlaySessionAdapter::CurrentViewpoint() const {
    const auto* cameraDomain = world_.Domain<CameraDomain>(kCameraDomainSlot);
    return cameraDomain ? cameraDomain->NativeViewpoint() : EngineRuntime::ViewpointDesc{};
}
bool PlaySessionAdapter::IsMainOpeningLevel(World::LevelId level) const noexcept {
    for (const auto& info : levelInfo_) {
        if (info.levelAsset == activeOpening_.level && world_.NativeLevel(info.instance) == level) {
            return true;
        }
    }
    return false;
}
World::WorldDesc PlaySessionAdapter::StartupWorld() const {
    World::WorldDesc result;
    if (!arena_.OnOwnerThread())
        return result;
    if (content_)
        result.name = content_->WorldName();
    else
        result.name = game_->StartupLevel().name;
    return result;
}
Core::RuntimeResult PlaySessionAdapter::OnWorldOpening(World::World& world,
                                                       const World::WorldDesc&,
                                                       Asset::AssetAccess worldAssets) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    openingAssets_ = worldAssets;
    if (fatalFailure_.present)
        return PlayDispatcher::FailureResult(fatalFailure_);
    DiscardLevel();
    committed_ = false;
    auto result = world_.Bind(world, openingAssets_);
    if (!result)
        return result;
    if (content_) {
        activeOpening_ = preparingOpening_;
        activeWorldAsset_ = preparingWorld_;
        activeDeclarations_ = content_->InitialLevels();
        levelInfo_ = {};
        setupEntered_ = {};
        levelReadyAttempted_ = {};
        levelCloseAttempted_ = {};
        startupViewpoint_ = {};
        return Core::RuntimeResult::Success();
    }
    result = Invoke(world_.key_, Stage::LevelSetup,
                    [&] { return game_->OnLevelSetup(world_.IssuedView()); });
    if (!result)
        return result;
    return PlayDispatcher::Prepare(world_, true);
}
Core::RuntimeResult PlaySessionAdapter::OnWorldReady(World::World&) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    auto result = PlayDispatcher::Start(world_, true);
    if (result && !content_) {
        world_.ready_ = true;
        if (auto* slot = arena_.OwnedSlot(world_.key_))
            slot->state = ScopeState::Open;
    }
    if (result && !content_)
        PlayDispatcher::Census(world_, "Ready");
    return result;
}
Core::RuntimeResult
PlaySessionAdapter::AdvanceLevelPreparation(const EngineRuntime::LevelPreparationRequest& request,
                                            Asset::AssetAccess access,
                                            EngineRuntime::LevelOperationStatus& status) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if (!content_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported);
    if (!request.operation.world)
        return AdvanceOpeningPreparation(
            {request.operation, request.world, request.level, request.rootKind}, access, status);
    return content_->PrepareLevel(
        {request.world, request.level, request.operation, request.rootKind, request.target}, access,
        status);
}
Core::RuntimeResult
PlaySessionAdapter::AdvanceOpeningPreparation(const EngineRuntime::ContentOpeningRequest& request,
                                              Asset::AssetAccess access,
                                              EngineRuntime::LevelOperationStatus& status) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if (!content_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::Unsupported);
    preparingOpening_ = request;
    preparingWorld_ = request.world;
    return content_->PrepareOpening(request, access, status);
}
EngineRuntime::GameCleanupResult
PlaySessionAdapter::FinishOpeningPreparation(const EngineRuntime::ContentOpeningRequest& request,
                                             bool committed) {
    if (!arena_.OnOwnerThread())
        return {PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation), false};
    return content_ ? content_->FinishOpening(request, committed)
                    : EngineRuntime::GameCleanupResult{};
}
EngineRuntime::GameCleanupResult
PlaySessionAdapter::CancelLevelPreparation(EngineRuntime::ContentOperationId id) {
    if (!arena_.OnOwnerThread())
        return {PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation), false};
    return content_ ? content_->ReleaseLevel(id) : EngineRuntime::GameCleanupResult{};
}
Core::RuntimeResult PlaySessionAdapter::OnAdditiveLevelOpening(World::World& native,
                                                               World::LevelId id,
                                                               std::uint32_t slot) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if (!content_ || &native != world_.native_ || slot >= 16)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    auto r = world_.AddLevelScope(id);
    if (!r)
        return r;
    world_.candidate_ = id;
    EngineRuntime::InitialLevelDesc descriptor;
    std::uint64_t rank = 0;
    r = world_.engine_->LevelDescriptor(slot, descriptor, rank);
    if (!r)
        return r;
    activeDeclarations_.levels[slot] = descriptor;
    activeDeclarations_.count = std::max(activeDeclarations_.count, slot + 1);
    world_.closeRank_[id.index] = rank;
    levelInfo_[slot] = {activeWorldAsset_, descriptor.asset, descriptor.key,
                        world_.LevelView(id).Reference(), activeOpening_.level};
    setupEntered_[slot] = levelReadyAttempted_[slot] = levelCloseAttempted_[slot] = false;
    CompositionRequirements requirements;
    r = content_->CompositionRequirements(slot, requirements);
    if (!r)
        return r;
    auto count = world_.orderCount_, components = world_.components_.Count();
    auto bytes = world_.nativeBytes_;
    if (!AddRequirements(requirements, world_.limits_, count, components, bytes) ||
        requirements.owners > world_.limits_.maxPendingPreparations - world_.pendingCount_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                       "Play.Level.Admission");
    r = content_->HoldLevel(slot, world_.levelAssets_[id.index]);
    if (!r)
        return r;
    r = InvokeLevel(id, Stage::LevelSetup, [&] {
        StartupViewSelection ignored;
        auto populated = content_->PopulateWithViewSelection(slot, world_.LevelView(id), ignored);
        if (!populated)
            return populated;
        setupEntered_[slot] = true;
        return game_->OnLevelInstanceSetup(world_.LevelView(id), levelInfo_[slot]);
    });
    if (!r)
        PlayDispatcher::Remember(world_, Recoverable(r), Hook::Setup);
    if (r)
        r = PlayDispatcher::Prepare(world_, true, id);
    if (r)
        r = PlayDispatcher::Start(world_, true, id);
    return Recoverable(r);
}
Core::RuntimeResult PlaySessionAdapter::OnAdditiveLevelReady(World::World& native,
                                                             World::LevelId id) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if (&native != world_.native_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    for (std::uint32_t i = 0; i < 16; ++i)
        if (world_.NativeLevel(levelInfo_[i].instance) == id) {
            if (levelReadyAttempted_[i])
                return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
            levelReadyAttempted_[i] = true;
            auto r = InvokeLevel(id, Stage::Start, [&] {
                return game_->OnLevelInstanceReady(world_.LevelView(id), levelInfo_[i]);
            });
            if (r) {
                if (auto* scope = arena_.OwnedSlot(world_.levelKeys_[id.index]))
                    scope->state = ScopeState::Open;
                world_.candidate_ = {};
            } else
                PlayDispatcher::Remember(world_, Recoverable(r), Hook::Start);
            return Recoverable(r);
        }
    return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound);
}
EngineRuntime::GameCleanupResult
PlaySessionAdapter::OnLevelClosingChecked(World::World& native, World::LevelId id, bool failed) {
    if (!arena_.OnOwnerThread())
        return {PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation), false};
    if (&native != world_.native_)
        return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument), false};
    if (auto* slot = arena_.OwnedSlot(world_.key_); slot && slot->active)
        return {Core::RuntimeResult::Success(), false};
    const auto reason =
        failed ? PlayEndReason::LevelActivationFailed : PlayEndReason::LevelUnloaded;
    auto previousCleanup = world_.cleanupFailure_;
    world_.cleanupFailure_ = {};
    PlayDispatcher::BeginLevelClose(world_, id, reason);
    Core::RuntimeResult error = Core::RuntimeResult::Success();
    for (std::uint32_t i = 0; i < 16; ++i)
        if (world_.NativeLevel(levelInfo_[i].instance) == id && setupEntered_[i] &&
            !levelCloseAttempted_[i]) {
            levelCloseAttempted_[i] = true;
            error = InvokeLevel(
                id, Stage::GameClosing,
                [&] {
                    return game_->OnLevelInstanceClosing(world_.LevelView(id), levelInfo_[i],
                                                         reason);
                },
                true);
            PlayDispatcher::Remember(world_, error, Hook::Closing);
            break;
        }
    auto r = PlayDispatcher::Drain(world_, id);
    auto cleanup = PlayDispatcher::FailureResult(world_.cleanupFailure_);
    world_.cleanupFailure_ = previousCleanup;
    if (!r)
        return {r, false};
    return {Recoverable(error ? cleanup : error), true};
}
EngineRuntime::GameCleanupResult PlaySessionAdapter::OnLevelReleaseChecked(World::World& native,
                                                                           World::LevelId id) {
    if (!arena_.OnOwnerThread())
        return {PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation), false};
    if (&native != world_.native_)
        return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument), false};
    auto released = PlayDispatcher::ReleaseLevel(world_, id);
    if (released.releaseReady)
        for (std::uint32_t i = 0; i < 16; ++i)
            if (world_.NativeLevel(levelInfo_[i].instance) == id) {
                if (content_)
                    content_->ReleaseResident(i);
                world_.levelAssets_[id.index] = {};
                levelInfo_[i] = {};
                setupEntered_[i] = false;
                break;
            }
    return released;
}
Core::RuntimeResult
PlaySessionAdapter::OnInitialLevelGroups(World::World& native,
                                         const std::array<World::LevelId, 16>& groups) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if (!content_ || &native != world_.native_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    auto levels = content_->InitialLevels();
    if (levels.count > 16)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    std::uint32_t owners = 0, components = 0;
    std::size_t bytes = 0;
    for (unsigned i = 0; i < levels.count; ++i)
        if (levels.levels[i].required) {
            CompositionRequirements r;
            auto checked = content_->CompositionRequirements(i, r);
            if (!checked)
                return checked;
            if (!AddRequirements(r, world_.limits_, owners, components, bytes) ||
                owners > world_.limits_.maxPendingPreparations)
                return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                               "Play.Initial.Admission");
        }
    for (std::uint32_t slot = 0; slot < levels.count; ++slot)
        if (levels.levels[slot].required) {
            auto id = groups[slot];
            if (!native.IsLevelOpen(id) || levelInfo_[slot].instance.IsValid())
                return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
            auto result = world_.AddLevelScope(id);
            if (!result)
                return result;
            auto level = world_.LevelView(id);
            EngineRuntime::InitialLevelDesc descriptor;
            std::uint64_t rank = 0;
            result = world_.engine_->LevelDescriptor(slot, descriptor, rank);
            if (!result)
                return result;
            world_.closeRank_[id.index] = rank;
            result = content_->HoldLevel(slot, world_.levelAssets_[id.index]);
            if (!result)
                return result;
            levelInfo_[slot] = {activeWorldAsset_, levels.levels[slot].asset,
                                levels.levels[slot].key, level.Reference(), activeOpening_.level};
        }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlaySessionAdapter::OnInitialLevelOpening(World::World& native,
                                                              World::LevelId id,
                                                              std::uint32_t slot) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if (!content_ || &native != world_.native_ || slot >= 16 ||
        !levelInfo_[slot].instance.IsValid() ||
        world_.NativeLevel(levelInfo_[slot].instance) != id || setupEntered_[slot])
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    auto level = world_.LevelView(id);
    return InvokeLevel(id, Stage::LevelSetup, [&] {
        auto populated = content_->PopulateWithViewSelection(slot, level, startupViewpoint_);
        if (!populated)
            return populated;
        setupEntered_[slot] = true;
        return game_->OnLevelInstanceSetup(level, levelInfo_[slot]);
    });
}
Core::RuntimeResult PlaySessionAdapter::OnInitialPopulationPrepared(World::World& native) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if (&native != world_.native_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    if (!content_)
        return Core::RuntimeResult::Success();
    if (startupViewpoint_.kind == StartupViewKind::LegacyOwner) {
        if (!startupViewpoint_.component.Empty())
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Startup.Selection");
        auto* cameraDomain = world_.Domain<CameraDomain>(kCameraDomainSlot);
        auto selected =
            cameraDomain
                ? cameraDomain->SelectViewpoint(startupViewpoint_.viewpoint)
                : PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                          "Play.Startup.Selection");
        if (!selected)
            return selected;
    } else if (startupViewpoint_.kind == StartupViewKind::ComponentKey) {
        if (startupViewpoint_.component.Empty() || !startupViewpoint_.viewpoint.object.IsValid())
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                           "Play.Startup.Selection");
    } else if (startupViewpoint_.kind != StartupViewKind::None)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Startup.Selection");
    return PlayDispatcher::Prepare(world_, true);
}
Core::RuntimeResult PlaySessionAdapter::OnInitialPopulationReady(World::World& native) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if (!content_)
        return Core::RuntimeResult::Success();
    if (&native != world_.native_ || world_.ready_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    if (startupViewpoint_.kind == StartupViewKind::ComponentKey) {
        PlayComponentRef camera;
        auto r = world_.ReferenceByKey(startupViewpoint_.viewpoint.object,
                                       startupViewpoint_.component.View(), camera);
        if (r) {
            auto* cameraDomain = world_.Domain<CameraDomain>(kCameraDomainSlot);
            r = cameraDomain ? cameraDomain->StageStartupCamera(camera)
                             : PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                                       "Play.Camera.Startup");
        }
        if (!r)
            return r;
    }
    auto levels = content_->InitialLevels();
    for (std::uint32_t i = 0; i < levels.count; ++i)
        if (setupEntered_[i]) {
            if (levelReadyAttempted_[i])
                return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
            auto id = world_.NativeLevel(levelInfo_[i].instance);
            levelReadyAttempted_[i] = true;
            auto result = InvokeLevel(id, Stage::Start, [&] {
                return game_->OnLevelInstanceReady(world_.LevelView(id), levelInfo_[i]);
            });
            if (!result)
                return result;
        }
    world_.ready_ = true;
    if (auto* slot = arena_.OwnedSlot(world_.key_))
        slot->state = ScopeState::Open;
    for (auto& key : world_.levelKeys_)
        if (auto* slot = arena_.OwnedSlot(key))
            slot->state = ScopeState::Open;
    PlayDispatcher::Census(world_, "Ready");
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlaySessionAdapter::OnTick(const EngineRuntime::GameUpdateContext& context) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if (fatalFailure_.present)
        return PlayDispatcher::FailureResult(fatalFailure_);
    // A retained close is resumed only by checked native-owner cleanup. Even a
    // direct Host caller cannot advance cohorts, author hooks or staged intent.
    if (world_.closing_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Tick.Closing");
    const float delta = static_cast<float>(context.time.deltaSeconds);
    if (!std::isfinite(delta) || (context.time.deltaSeconds > 0 && delta <= 0)) {
        auto failure =
            PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Delta");
        PlayDispatcher::Remember(world_, failure, Hook::Frame);
        return failure;
    }
    if (world_.native_ && context.world != world_.native_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    if (world_.native_ && context.world == world_.native_)
        committed_ = true;
    if (world_.native_) {
        // BeginFrame freezes/applies queued topology before any author hook.
        // EngineRuntime's PrepareWorld has fenced and applied its prior capture;
        // KeepWorld settles current poses through World, without an executor seat.
        auto result = PlayDispatcher::BeginFrame(world_);
        if (!result)
            return FailStep(result);
        result = PlayDispatcher::Prepare(world_, false);
        if (!result)
            return FailStep(result);
        result = PlayDispatcher::Start(world_, false);
        if (!result)
            return FailStep(result);
        result = PlayComponentDispatcher::Dynamic(world_);
        if (!result)
            return FailStep(result);
    }
    auto result = Invoke(world_.native_ ? world_.key_ : sessionKey_, Stage::GameFrame, [&] {
        if (boot_.resourceProbe) {
            auto manager = game_->GetLevelManager();
            if (arena_.resetSession_ && arena_.resetSession_ != world_.session_) {
                PlayContentStatistics stats;
                PlayLevelStatus status;
                const auto old = arena_.resetManager_.ContentStatistics(stats).Code();
                const auto token = manager.RequestStatus(arena_.resetRequest_, status).Code();
                if (old != Core::RuntimeResultCode::Cancelled ||
                    token != Core::RuntimeResultCode::NotFound)
                    return PlayAccessArena::Result(Core::RuntimeResultCode::DataInvalid,
                                                   "Play.SessionReset.Qualification");
                char text[160]{};
                std::snprintf(text, sizeof(text),
                              "old=%llu;next=%llu;manager=Cancelled;token=NotFound;sameArena=1",
                              (unsigned long long)arena_.resetSession_,
                              (unsigned long long)world_.session_);
                auto recorded = game_->RecordDiagnostic("Play.SessionReset", text);
                if (!recorded)
                    return recorded;
            }
            if (activeOpening_.operation.IsValid()) {
                const auto id = activeOpening_.operation;
                arena_.resetManager_ = manager;
                arena_.resetRequest_ = {id.domain, id.world, id.attempt, id.slot, id.generation};
                arena_.resetSession_ = world_.session_;
            } else if (arena_.resetSession_ && arena_.resetSession_ != world_.session_) {
                arena_.resetSession_ = 0;
            }
        }
        return game_->OnFrame(delta);
    });
    if (!result)
        return FailStep(result);
    if (world_.closing_)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Tick.Closing");
    if (world_.native_) {
        result = PlayDispatcher::Update(world_, delta);
        if (!result)
            return FailStep(result);
        if (world_.closing_)
            return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                           "Play.Tick.Closing");
        result = PlayDispatcher::Drain(world_);
        if (!result)
            return FailStep(result);
    }
    return FlushLevel();
}
EngineRuntime::GameCleanupResult
PlaySessionAdapter::OnWorldClosing(World::World&, ObjectRuntime::ObjectCloseAccess access,
                                   EngineRuntime::WorldCloseReason reason) {
    if (!arena_.OnOwnerThread())
        return {PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation), false};
    DiscardLevel();
    committed_ = false;
    if (!world_.native_)
        return {};
    const auto ending =
        reason == EngineRuntime::WorldCloseReason::Replaced        ? PlayEndReason::LevelChanged
        : reason == EngineRuntime::WorldCloseReason::StartupFailed ? PlayEndReason::StartupFailed
                                                                   : PlayEndReason::SessionEnded;
    Core::RuntimeResult manager = Core::RuntimeResult::Success();
    PlayDispatcher::BeginClose(world_, ending);
    // An advanced native caller may request shutdown while an author/visitor
    // still borrows an object. Retain backing ownership and resume only after
    // that outer stack unwinds; no author closing attempt has happened yet.
    if (auto* slot = arena_.OwnedSlot(world_.key_); slot && slot->active)
        return {Core::RuntimeResult::Success(), false};
    if (content_) {
        std::array<unsigned, 16> order{};
        for (unsigned i = 0; i < 16; ++i)
            order[i] = i;
        std::sort(order.begin(), order.end(), [&](unsigned a, unsigned b) {
            const auto rank = [&](unsigned i) {
                return levelInfo_[i].instance.IsValid()
                           ? world_.closeRank_[levelInfo_[i].instance.index]
                           : 0;
            };
            return rank(a) > rank(b);
        });
        for (auto slot : order) {
            if (!setupEntered_[slot] || levelCloseAttempted_[slot])
                continue;
            levelCloseAttempted_[slot] = true;
            auto id = world_.NativeLevel(levelInfo_[slot].instance);
            auto closing = InvokeLevel(
                id, Stage::GameClosing,
                [&] {
                    return game_->OnLevelInstanceClosing(world_.LevelView(id), levelInfo_[slot],
                                                         ending);
                },
                true);
            PlayDispatcher::Remember(world_, closing, Hook::Closing);
            if (!closing && manager)
                manager = closing;
        }
    }
    if (!world_.closingHookAttempted_) {
        world_.closingHookAttempted_ = true;
        auto closed = Invoke(
            world_.key_, Stage::GameClosing, [&] { return game_->OnLevelClosing(ending); }, true);
        if (manager && !closed)
            manager = closed;
    }
    PlayDispatcher::Remember(world_, manager, Hook::Closing);
    auto result = PlayDispatcher::Close(world_, access, ending);
    if (result.releaseReady && content_)
        for (unsigned i = 0; i < 16; ++i)
            content_->ReleaseResident(i);
    if (!manager && result.result)
        result.result = Bounded(manager);
    return result;
}
EngineRuntime::GameCleanupResult PlaySessionAdapter::OnShutdown() {
    if (!arena_.OnOwnerThread())
        return {PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation), false};
    DiscardLevel();
    if (shutdownReady_)
        return {PlayDispatcher::FailureResult(shutdownFailure_), true};
    if (world_.native_)
        return {
            PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition, "Play.Shutdown"),
            false};
    if (entered_ && !shutdownAttempted_) {
        shutdownAttempted_ = true;
        auto result =
            Invoke(sessionKey_, Stage::SessionShutdown, [&] { return game_->OnShutdown(); }, true);
        if (!result) {
            PlayDispatcher::SaveSummary(shutdownFailure_, result, Hook::Shutdown, world_);
            PlayDispatcher::Remember(world_, result, Hook::Shutdown);
        }
    }
    if (content_) {
        EngineRuntime::GameCleanupResult closed;
        try {
            closed = content_->CloseChecked();
        } catch (...) {
            providerCloseRetained_ = true;
            return {
                PlayAccessArena::Result(Core::RuntimeResultCode::GameFailure, "Play.Content.Close"),
                false};
        }
        providerCloseRetained_ = !closed.releaseReady;
        if (!closed.releaseReady)
            return closed;
        if (!closed.result)
            PlayDispatcher::SaveSummary(shutdownFailure_, closed.result, Hook::Shutdown, world_);
        content_.reset();
    }
    game_->owner_ = nullptr;
    arena_.Release(sessionKey_);
    sessionReleased_ = true;
    shutdownReady_ = true;
    return {PlayDispatcher::FailureResult(shutdownFailure_), true};
}
Core::RuntimeResult PlaySessionAdapter::FailStep(const Core::RuntimeResult& failure) {
    DiscardLevel();
    PlayDispatcher::SaveSummary(fatalFailure_, failure, Hook::Frame, world_);
    PlayDispatcher::Remember(world_, failure, Hook::Frame);
    if (world_.native_) {
        PlayDispatcher::BeginClose(world_, PlayEndReason::SessionEnded);
        if (!world_.closingHookAttempted_) {
            world_.closingHookAttempted_ = true;
            auto closing = Invoke(
                world_.key_, Stage::GameClosing,
                [&] { return game_->OnLevelClosing(PlayEndReason::SessionEnded); }, true);
            PlayDispatcher::Remember(world_, closing, Hook::Closing);
        }
        auto drained = PlayDispatcher::Drain(world_);
        if (!drained)
            PlayDispatcher::Remember(world_, drained, Hook::Release);
    }
    return failure; // original manager/dispatch error remains primary
}
Core::RuntimeResult PlaySessionAdapter::RequestLevel(PlayLevelDesc level) {
    if (content_)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Play.RequestLevel",
                                            "Use explicit World/Level content operations.",
                                            Core::RuntimeResultSeverity::Recoverable);
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation,
                                       "Play.RequestLevel");
    auto key = world_.native_ ? world_.key_ : sessionKey_;
    auto code = arena_.CheckCode(key, Operation::RequestLevel);
    if (code != Core::RuntimeResultCode::Success)
        return PlayAccessArena::Result(code, "Play.RequestLevel");
    if (level.name.empty())
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.RequestLevel");
    const auto base = baseMetadata_, limit = arena_.Limits().metadataBytes;
    // Adopt the value's bounded retained capacity. The accounting is
    // conservative for an inline small string and includes its terminator.
    if (base > limit || level.name.capacity() >= limit - base)
        return PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                       "Play.RequestLevel");
    const auto bytes = level.name.capacity() + 1;
    pendingLevel_ = std::move(level);
    world_.metadataBytes_ = base + bytes;
    levelOriginWorld_ = world_.native_ ? world_.key_.world : 0;
    levelOriginGeneration_ = world_.native_ ? world_.key_.worldGeneration : 0;
    return Core::RuntimeResult::Success();
}
PlayContentResult PlaySessionAdapter::OpenWorld(Asset::AssetId id) {
    if (!arena_.OnOwnerThread())
        return {PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation)};
    auto code =
        arena_.CheckCode(world_.native_ ? world_.key_ : sessionKey_, Operation::RequestLevel);
    if (code != Core::RuntimeResultCode::Success)
        return {PlayAccessArena::Result(code)};
    EngineRuntime::LevelRequestReceipt receipt;
    auto r = world_.engine_->RequestOpenWorld(id, receipt);
    if (!r)
        return {r};
    auto op = receipt.operation;
    return {r,
            {op.domain, op.world, op.attempt, op.slot, op.generation},
            static_cast<PlayContentDisposition>(receipt.disposition)};
}
Core::RuntimeResult PlaySessionAdapter::StartupStatus(PlayStartupStatus& out) const {
    auto code =
        arena_.CheckCode(world_.native_ ? world_.key_ : sessionKey_, Operation::RequestLevel);
    if (code != Core::RuntimeResultCode::Success)
        return PlayAccessArena::Result(code);
    auto s = world_.engine_->GetStartupStatus();
    out = {static_cast<PlayStartupState>(s.state), s.world, s.code, s.level,
           static_cast<PlayContentRootKind>(s.rootKind)};
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlaySessionAdapter::RequestStatus(PlayContentRequestId id,
                                                      PlayLevelStatus& out) const {
    auto code =
        arena_.CheckCode(world_.native_ ? world_.key_ : sessionKey_, Operation::RequestLevel);
    if (code != Core::RuntimeResultCode::Success)
        return PlayAccessArena::Result(code);
    return world_.ContentStatus(id, out);
}
Core::RuntimeResult PlaySessionAdapter::ContentStatistics(PlayContentStatistics& out) const {
    auto key = world_.native_ ? world_.key_ : sessionKey_;
    auto code = arena_.CheckCode(key, Operation::RequestLevel);
    if (code != Core::RuntimeResultCode::Success)
        return PlayAccessArena::Result(code);
    auto native = world_.engine_->ContentResources();
    PlayContentStatistics value;
    value.gpuAllocated = native.gpuAllocated;
    value.gpuRetiring = native.gpuRetiring;
    value.submitted = native.submitted;
    value.completed = native.completed;
    value.cpuAllocated = native.cpuAllocated;
    value.tuples = native.tuples;
    value.meshes = native.meshes;
    value.materials = native.materials;
    value.textures = native.textures;
    value.claims = native.claims;
    value.scopes = native.scopes;
    value.demands = native.demands;
    value.requests = native.requests;
    value.pending = native.pending;
    value.heldPackets = native.heldPackets;
    value.planCurrent = native.memory.planCurrent;
    value.planPeak = native.memory.planPeak;
    value.planReserved = native.memory.planReserved;
    value.nativeRequested = native.memory.nativeRequested;
    value.nativeReserved = native.memory.nativeReserved;
    value.frameworkMetadata = native.memory.frameworkMetadata;
    world_.ComponentStatistics(value);
    out = value;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlaySessionAdapter::ContentRetention(PlayContentRetention& out) const {
    auto key = world_.native_ ? world_.key_ : sessionKey_;
    auto code = arena_.CheckCode(key, Operation::RequestLevel);
    if (code != Core::RuntimeResultCode::Success)
        return PlayAccessArena::Result(code);
    EngineRuntime::GameContentRetentionObservation obs{};
    auto r = world_.engine_->ContentRetention(obs);
    if (!r)
        return r;
    PlayContentRetention value{};
    value.sessionGeneration = obs.sessionGeneration;
    value.deviceEpoch = obs.deviceEpoch;
    value.submittedWatermark = obs.submittedWatermark;
    value.completedWatermark = obs.completedWatermark;
    value.cpuAllocatedBytes = obs.cpuAllocatedBytes;
    value.cpuMetadataBytes = obs.cpuMetadataBytes;
    value.gpuAllocatedBytes = obs.gpuAllocatedBytes;
    value.gpuRetiringBytes = obs.gpuRetiringBytes;
    value.currentBytes = obs.currentBytes;
    value.retiringBytes = obs.retiringBytes;
    value.reasons = obs.reasons;
    value.demands = obs.demands;
    value.claims = obs.claims;
    value.pins = obs.pins;
    value.tuples = obs.tuples;
    value.heldPackets = obs.heldPackets;
    value.entryCount = obs.entryCount;
    for (std::uint32_t i = 0; i < obs.entryCount && i < value.entries.size(); ++i) {
        const auto& src = obs.entries[i];
        auto& dst = value.entries[i];
        dst.asset = src.asset;
        dst.selectionDomain = src.selection.domain;
        dst.selectionIndex = src.selection.index;
        dst.selectionGeneration = src.selection.generation;
        dst.generation = src.generation;
        dst.reasons = src.reasons;
        dst.demands = src.demands;
        dst.claims = src.claims;
        dst.pins = src.pins;
        dst.resourceUsers = src.resourceUsers;
        dst.currentBytes = src.currentBytes;
        dst.retiringBytes = src.retiringBytes;
        dst.submittedWatermark = src.submittedWatermark;
        dst.completedWatermark = src.completedWatermark;
    }
    PlayContentStatistics stats{};
    const auto mem = world_.engine_->ContentResources().memory;
    value.planCurrent = mem.planCurrent;
    value.planPeak = mem.planPeak;
    value.planReserved = mem.planReserved;
    value.nativeRequested = mem.nativeRequested;
    value.nativeReserved = mem.nativeReserved;
    value.frameworkMetadata = mem.frameworkMetadata;
    world_.ComponentStatistics(stats);
    value.components = stats.components;
    value.pendingComponents = stats.pendingComponents;
    value.endingComponents = stats.endingComponents;
    value.retiringComponents = stats.retiringComponents;
    out = value;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlaySessionAdapter::TrimContentCache() {
    auto key = world_.native_ ? world_.key_ : sessionKey_;
    auto code = arena_.CheckCode(key, Operation::RequestLevel);
    if (code != Core::RuntimeResultCode::Success)
        return PlayAccessArena::Result(code);
    auto* slot = arena_.OwnedSlot(key);
    if (!slot || !slot->active || slot->baseStage != Stage::GameFrame ||
        slot->ceilingSlot != UINT32_MAX)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
    return world_.engine_->TrimContentCache();
}
void PlaySessionAdapter::DiscardLevel() noexcept {
    pendingLevel_.reset();
    levelOriginWorld_ = 0;
    levelOriginGeneration_ = 0;
    world_.metadataBytes_ = baseMetadata_;
}
Core::RuntimeResult PlaySessionAdapter::FlushLevel() {
    if (!pendingLevel_)
        return Core::RuntimeResult::Success();
    if (levelOriginWorld_) {
        if (!world_.native_ || world_.key_.world != levelOriginWorld_ ||
            world_.key_.worldGeneration != levelOriginGeneration_) {
            DiscardLevel();
            return Core::RuntimeResult::Success();
        }
        if (!committed_)
            return Core::RuntimeResult::Success();
    }
    World::WorldDesc desc;
    desc.name = std::move(pendingLevel_->name);
    auto result = world_.engine_->RequestOpenWorld(std::move(desc));
    DiscardLevel();
    return result;
}
Core::RuntimeResult PlaySessionAdapter::Diagnostic(const char* stage, const char* message,
                                                   bool critical) {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation, "Play.Diagnostic");
    if (!stage || !message)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    auto key = world_.native_ ? world_.key_ : sessionKey_;
    auto code = arena_.CheckCode(key, Operation::Diagnostic);
    if (code != Core::RuntimeResultCode::Success)
        return PlayAccessArena::Result(code);
    std::array<char, 49> label{};
    std::array<char, 193> text{};
    std::strncpy(label.data(), stage, label.size() - 1);
    std::strncpy(text.data(), message, text.size() - 1);
    if (world_.diagnostics_) {
        if (critical)
            world_.diagnostics_->RecordCritical(label.data(), text.data());
        else
            world_.diagnostics_->Record(label.data(), text.data());
    }
    return Core::RuntimeResult::Success();
}
}
