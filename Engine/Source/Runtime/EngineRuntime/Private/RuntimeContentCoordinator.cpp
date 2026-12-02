#include "RuntimeContentCoordinator.h"

#include <algorithm>
#include <array>
#include <cstdint>

namespace JetEngine::EngineRuntime {

RuntimeContentCoordinator::RuntimeContentCoordinator(
    Asset::IAssetByteSource* bytes, const Asset::ProjectContentDesc* startupContent,
    Asset::ProjectContentLimits contentLimits, RuntimeSessionGeneration sessionGeneration,
    std::uint32_t preparationWorkers)
    : byteSource_(bytes), startupContent_(startupContent), contentLimits_(contentLimits),
      preparationWorkers_(preparationWorkers), preparationExecutor_(preparationWorkers) {
    if (bytes && startupContent) {
        contentLoader_ = std::make_unique<Asset::ProjectContentLoader>(
            *bytes, sessionGeneration, contentLimits);
    }
}

Core::RuntimeResult RuntimeContentCoordinator::ValidateStartupInputs() const {
    if (preparationWorkers_ > 2) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Preparation.Workers",
                                            "Only zero, one or two workers are supported.");
    }
    if (startupContent_ && !contentLoader_) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Asset.Source",
                                            "Selected content requires a byte source.");
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult RuntimeContentCoordinator::InitializeAssets(
    RuntimeSessionGeneration sessionGeneration, WorldContext& worldContext,
    Renderer::SceneRenderer& sceneRenderer) {
    Asset::AssetServiceLimits assetLimits;
    assetLimits.content = contentLimits_;
    assets_ = std::make_unique<Asset::AssetSessionService>(
        byteSource_, sessionGeneration, startupContent_, assetLimits);
    auto result = assets_->Initialize();
    if (!result)
        return result;
    result = assets_->OpenScope(sessionAssets_);
    if (!result)
        return result;
    worldContext.SetAssetService(assets_.get());
    sceneRenderer.SetAssetService(assets_.get());
    return Core::RuntimeResult::Success();
}

void RuntimeContentCoordinator::BeginShutdownAssets() noexcept {
    if (assets_)
        (void)assets_->BeginShutdown();
}

Core::RuntimeResult RuntimeContentCoordinator::DrainAssets() {
    return assets_ ? assets_->Drain() : Core::RuntimeResult::Success();
}

Core::RuntimeResult RuntimeContentCoordinator::ShutdownAssets(
    WorldContext& worldContext, Renderer::SceneRenderer& sceneRenderer) {
    if (assets_) {
        auto drained = assets_->Shutdown();
        if (!drained)
            return drained;
        worldContext.SetAssetService(nullptr);
        assets_.reset();
        sessionAssets_ = {};
    }
    sceneRenderer.SetAssetService(nullptr);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult RuntimeContentCoordinator::PrepareAssets() {
    if (!assets_)
        return Core::RuntimeResult::Success();
    auto pumped = assets_->Pump(true);
    if (!pumped)
        return pumped;
    std::array<Asset::AssetSessionService::PreparationWork, 64> captured;
    std::size_t count = 0;
    Core::RuntimeResult admission = Core::RuntimeResult::Success();
    for (; count < captured.size(); ++count) {
        auto result = assets_->CapturePreparation(captured[count]);
        if (!result) {
            if (result.Code() != Core::RuntimeResultCode::NotFound)
                admission = result;
            break;
        }
        Private::BoundedWorkExecutor::Work work;
        work.context = &captured[count];
        work.prepare = [](void* context) {
            Asset::AssetSessionService::Prepare(
                *static_cast<Asset::AssetSessionService::PreparationWork*>(context));
        };
        const auto ranges = captured[count].Access();
        for (std::size_t i = 0; i < ranges.size(); ++i)
            work.access[i] = {ranges[i].begin, ranges[i].size, ranges[i].write};
        if (!preparationExecutor_.Admit(work))
            Asset::AssetSessionService::Prepare(captured[count]);
    }
    try {
        preparationExecutor_.Fence();
    } catch (...) {
        for (std::size_t i = 0; i < count; ++i)
            Asset::AssetSessionService::Prepare(captured[i]);
    }
    for (std::size_t i = 0; i < count; ++i) {
        auto applied = assets_->ApplyPreparation(captured[i]);
        if (!applied)
            return applied;
    }
    if (!admission && admission.Code() != Core::RuntimeResultCode::CapacityExceeded)
        return admission;
    return !admission ? assets_->Pump(false) : Core::RuntimeResult::Success();
}

void RuntimeContentCoordinator::PrepareWorld(WorldContext& worldContext) {
    auto* world = worldContext.CurrentWorld();
    if (!world)
        return;
    World::World::SettlementWork captured;
    if (!world->CaptureSettlement(captured)) {
        worldContext.SettleCurrentWorldTransforms();
        return;
    }
    Private::BoundedWorkExecutor::Work work;
    work.context = &captured;
    work.prepare = [](void* context) {
        World::World::Prepare(*static_cast<World::World::SettlementWork*>(context));
    };
    const auto ranges = captured.Access();
    for (std::size_t i = 0; i < ranges.size(); ++i)
        work.access[i] = {ranges[i].begin, ranges[i].size, ranges[i].write};
    if (!preparationExecutor_.Admit(work))
        World::World::Prepare(captured);
    try {
        preparationExecutor_.Fence();
    } catch (...) {
        World::World::Prepare(captured);
    }
    if (!world->ApplySettlement(captured))
        worldContext.SettleCurrentWorldTransforms();
}

ContentResourceStatistics RuntimeContentCoordinator::ContentResources(
    const IGameInstance* gameInstance, const Renderer::SceneRenderer& sceneRenderer,
    RenderBackend::IRenderBackend* backend,
    const std::array<Private::FramePacketPool::Lease, 2>& heldPackets) const noexcept {
    ContentResourceStatistics s;
    if (gameInstance != nullptr) {
        auto* mutableGame = const_cast<IGameInstance*>(gameInstance);
        if (auto* prep = mutableGame->QueryLevelPreparationHost())
            s.memory = prep->ContentMemory();
    }
    auto residency = sceneRenderer.ResidencyStats();
    s.tuples = residency.tuples;
    s.meshes = residency.meshes;
    s.materials = residency.materials;
    s.textures = residency.textures;
    s.claims = residency.claims;
    if (assets_) {
        auto a = assets_->Stats();
        s.scopes = a.scopes;
        s.demands = a.demands;
        s.requests = a.requests;
        s.pending = a.pending;
        s.cpuAllocated = a.allocatedBytes;
    }
    RenderBackend::RenderResourceStats gpu;
    if (backend != nullptr && backend->Diagnostics().QueryResourceStats(gpu)) {
        s.gpuAllocated = gpu.allocatedBytes;
        s.gpuRetiring = gpu.retiringBytes;
        s.submitted = gpu.submittedSerial;
        s.completed = gpu.completedSerial;
    }
    for (const auto& held : heldPackets)
        s.heldPackets += bool(held);
    return s;
}

Core::RuntimeResult RuntimeContentCoordinator::ContentRetention(
    GameContentRetentionObservation& out, const RuntimeContentStateView& state,
    const Renderer::SceneRenderer& sceneRenderer, RenderBackend::IRenderBackend* backend,
    const std::array<Private::FramePacketPool::Lease, 2>& heldPackets) const {
    GameContentRetentionObservation obs{};
    obs.sessionGeneration = state.sessionGeneration;
    obs.deviceEpoch =
        (state.graphicsInitialized && backend != nullptr) ? backend->Device().DeviceEpoch() : 0;
    if (assets_) {
        Asset::AssetRetentionObservation assetObs{};
        auto ar = assets_->ObserveRetention(assetObs);
        if (!ar)
            return ar;
        obs.cpuAllocatedBytes = assetObs.allocatedBytes;
        obs.cpuMetadataBytes = assetObs.metadataBytes;
        obs.demands = assets_->Stats().demands;
        for (std::uint32_t i = 0; i < assetObs.entryCount && obs.entryCount < obs.entries.size();
             ++i) {
            const auto& e = assetObs.entries[i];
            GameContentRetentionEntry item{};
            item.asset = e.asset;
            item.generation = e.generation;
            item.demands = e.demands;
            item.currentBytes = e.currentBytes;
            item.retiringBytes = e.pendingBytes;
            if (Asset::HasReason(e.reasons, Asset::AssetRetentionReason::LevelDemand))
                item.reasons |=
                    static_cast<std::uint32_t>(GameContentRetentionReason::LevelDemand);
            if (Asset::HasReason(e.reasons, Asset::AssetRetentionReason::Preparation) ||
                Asset::HasReason(e.reasons, Asset::AssetRetentionReason::Cancellation))
                item.reasons |= static_cast<std::uint32_t>(
                    GameContentRetentionReason::PreparationOrCancellation);
            if (Asset::HasReason(e.reasons, Asset::AssetRetentionReason::ReusableCache))
                item.reasons |=
                    static_cast<std::uint32_t>(GameContentRetentionReason::ReusableCache);
            if (Asset::HasReason(e.reasons, Asset::AssetRetentionReason::RetiringFailure))
                item.reasons |= static_cast<std::uint32_t>(GameContentRetentionReason::Retiring);
            obs.reasons |= item.reasons;
            obs.currentBytes += item.currentBytes;
            obs.retiringBytes += item.retiringBytes;
            obs.entries[obs.entryCount++] = item;
        }
    }
    RenderCore::GpuRetentionObservation gpuObs{};
    auto gr = sceneRenderer.ObserveResidencyRetention(gpuObs);
    if (!gr)
        return gr;
    obs.claims = gpuObs.stats.claims;
    obs.tuples = gpuObs.stats.tuples;
    obs.submittedWatermark = gpuObs.submittedWatermark;
    obs.completedWatermark = gpuObs.completedWatermark;
    obs.gpuAllocatedBytes = gpuObs.gpuAllocatedBytes;
    obs.gpuRetiringBytes = gpuObs.gpuRetiringBytes;
    for (const auto& held : heldPackets)
        obs.heldPackets += bool(held);
    if (obs.heldPackets > 0)
        obs.reasons |= static_cast<std::uint32_t>(GameContentRetentionReason::HeldPacket);
    RenderBackend::RenderResourceStats gpuStats{};
    if (state.graphicsInitialized && backend != nullptr &&
        backend->Diagnostics().QueryResourceStats(gpuStats)) {
        obs.submittedWatermark = std::max(obs.submittedWatermark, gpuStats.submittedSerial);
        obs.completedWatermark = gpuStats.completedSerial;
        obs.gpuAllocatedBytes = gpuStats.allocatedBytes;
        obs.gpuRetiringBytes = gpuStats.retiringBytes;
    }
    for (std::uint32_t i = 0; i < gpuObs.entryCount && obs.entryCount < obs.entries.size(); ++i) {
        const auto& g = gpuObs.entries[i];
        GameContentRetentionEntry item{};
        item.asset = g.content.selection.IsValid() ? Asset::AssetId{} : g.content.mesh;
        item.selection = g.content.selection;
        item.generation = g.tupleGeneration ? g.tupleGeneration : g.entryGeneration;
        item.claims = g.claims;
        item.pins = g.pins;
        item.resourceUsers = g.resourceUsers;
        item.currentBytes = g.estimatedGpuBytes;
        item.submittedWatermark = g.submittedFence;
        item.completedWatermark = g.completedFence;
        if (RenderCore::HasReason(g.reasons, RenderCore::GpuRetentionReason::ScopeClaim))
            item.reasons |= static_cast<std::uint32_t>(GameContentRetentionReason::GpuClaim);
        if (RenderCore::HasReason(g.reasons, RenderCore::GpuRetentionReason::HeldPacket))
            item.reasons |= static_cast<std::uint32_t>(GameContentRetentionReason::HeldPacket);
        if (RenderCore::HasReason(g.reasons, RenderCore::GpuRetentionReason::IncompleteFence))
            item.reasons |=
                static_cast<std::uint32_t>(GameContentRetentionReason::IncompleteFence);
        if (RenderCore::HasReason(g.reasons, RenderCore::GpuRetentionReason::ReusableCache))
            item.reasons |= static_cast<std::uint32_t>(GameContentRetentionReason::ReusableCache);
        if (RenderCore::HasReason(g.reasons, RenderCore::GpuRetentionReason::Retiring))
            item.reasons |= static_cast<std::uint32_t>(GameContentRetentionReason::Retiring);
        if (RenderCore::HasReason(g.reasons, RenderCore::GpuRetentionReason::PendingUpload))
            item.reasons |= static_cast<std::uint32_t>(GameContentRetentionReason::PendingUpload);
        if (RenderCore::HasReason(g.reasons, RenderCore::GpuRetentionReason::Retiring) ||
            RenderCore::HasReason(g.reasons, RenderCore::GpuRetentionReason::IncompleteFence))
            item.retiringBytes = g.estimatedGpuBytes;
        obs.pins += g.pins;
        obs.reasons |= item.reasons;
        obs.currentBytes += item.currentBytes;
        obs.retiringBytes += item.retiringBytes;
        obs.entries[obs.entryCount++] = item;
    }
    out = obs;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult RuntimeContentCoordinator::DrainContent(
    std::uint64_t targetSubmission, bool waitIdle, bool graphicsInitialized,
    Private::FramePacketPool& framePackets,
    std::array<Private::FramePacketPool::Lease, 2>& heldPackets,
    Renderer::SceneRenderer& sceneRenderer, RenderBackend::IRenderBackend* backend) {
    for (auto& held : heldPackets)
        held.Reset();
    if (!framePackets.Drain()) {
        sceneRenderer.CollectContent();
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "FramePublication.Drain",
                                            "A consumer lease remains outstanding.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    RenderBackend::RenderResourceStats gpu{};
    if (graphicsInitialized && backend != nullptr &&
        backend->Diagnostics().QueryResourceStats(gpu)) {
        const auto watermark = targetSubmission > 0 ? targetSubmission : gpu.submittedSerial;
        if (watermark > 0 && gpu.completedSerial < watermark) {
            if (waitIdle) {
                auto waited = backend->Device().WaitIdle();
                if (!waited) {
                    sceneRenderer.CollectContent();
                    return waited;
                }
                (void)backend->Diagnostics().QueryResourceStats(gpu);
            }
            if (gpu.completedSerial < watermark) {
                sceneRenderer.CollectContent();
                return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                     "Content.Drain");
            }
        }
    }
    if (assets_) {
        auto pumped = assets_->Pump();
        if (!pumped)
            return pumped;
    }
    sceneRenderer.TrimContent();
    if (assets_) {
        auto trimmed = assets_->TrimCache();
        if (!trimmed)
            return trimmed;
        if (assets_->Stats().pending > 0)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                "Content.Drain",
                                                "Pending CPU preparation or cancellation remains.",
                                                Core::RuntimeResultSeverity::Recoverable);
    }
    if (sceneRenderer.HasPins())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "Content.Drain", "Held packet content pins remain.",
                                            Core::RuntimeResultSeverity::Recoverable);
    if (targetSubmission > 0 && sceneRenderer.ResidencyStats().fencedUnclaimed > 0)
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                             "Content.Drain");
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult RuntimeContentCoordinator::TrimContentCache(
    Private::FramePacketPool& framePackets,
    std::array<Private::FramePacketPool::Lease, 2>& heldPackets,
    Renderer::SceneRenderer& sceneRenderer) {
    for (auto& held : heldPackets)
        held.Reset();
    framePackets.CollectReturned();
    sceneRenderer.TrimContent();
    return assets_ ? assets_->TrimCache() : Core::RuntimeResult::Success();
}

Core::RuntimeResult RuntimeContentCoordinator::QueryVisual(
    const GameVisualQuery& query, GameVisualObservation& output,
    const RuntimeContentStateView& state, const WorldContext& worldContext,
    Renderer::SceneRenderer& sceneRenderer, RenderBackend::IRenderBackend* backend) {
    if (visualThread_ != std::this_thread::get_id())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation,
                                            "Game.VisualQuery", "Owner thread required.");
    const auto* world = worldContext.PopulationWorld();
    if (worldContext.HasRetainedWorld())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled, "Game.VisualQuery",
                                            "World is closing.");
    const auto scope = query.sceneScope;
    if (!world || query.sessionGeneration != state.sessionGeneration ||
        query.world != world->Id() || query.worldGeneration != world->Generation() ||
        !query.sceneScope.IsValid() || !worldContext.OwnsContentScope(scope) || !assets_ ||
        !assets_->Access(scope).IsOpen() || !query.mesh.IsValid() || !query.material.IsValid())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Game.VisualQuery",
                                            "Query does not match the current population scope.");
    GameVisualObservation observed;
    observed.sessionGeneration = state.sessionGeneration;
    observed.world = query.world;
    observed.worldGeneration = query.worldGeneration;
    observed.sceneScope = scope;
    observed.deviceEpoch = backend != nullptr ? backend->Device().DeviceEpoch() : 0;
    if (state.surfaceState == SurfaceState::Loaded && state.sceneRendererLoaded) {
        RenderCore::RenderContentObservation lower;
        auto result = sceneRenderer.QueryContent({scope, {query.mesh, query.material}}, lower);
        if (!result)
            return result;
        switch (lower.state) {
        case RenderCore::RenderContentState::NotRequested:
            observed.state = GameVisualState::NotRequested;
            break;
        case RenderCore::RenderContentState::Loading:
            observed.state = GameVisualState::Loading;
            break;
        case RenderCore::RenderContentState::Ready:
            observed.state = GameVisualState::Ready;
            break;
        case RenderCore::RenderContentState::Failed:
            observed.state = GameVisualState::Failed;
            break;
        case RenderCore::RenderContentState::Unavailable:
            observed.state = GameVisualState::Unavailable;
            break;
        }
        observed.code = lower.code;
        observed.stage = static_cast<std::uint32_t>(lower.stage);
        observed.frame = lower.frame;
        observed.deviceEpoch = lower.deviceEpoch;
        observed.surfaceGeneration = lower.surfaceGeneration;
    }
    output = observed;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult RuntimeContentCoordinator::ReserveSelection(
    const GameMeshSelectionRequest& req, RenderCore::RenderSelectionId& outSel,
    GameMeshSelectionTicket& outTicket, const RuntimeContentStateView& state,
    const WorldContext& worldContext, Renderer::SceneRenderer& sceneRenderer,
    RenderBackend::IRenderBackend* backend) {
    if (visualThread_ != std::this_thread::get_id())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation,
                                            "Engine.Selection.Reserve", "Owner thread required.");
    if (!state.graphicsInitialized || backend == nullptr || !assets_ ||
        state.sessionState == SessionState::Terminated ||
        state.sessionState == SessionState::ShuttingDown || state.shutdownBeginReady ||
        worldContext.HasRetainedWorld())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                            "Engine.Selection.Reserve", "Session unavailable.");
    const auto cap = backend->Resources().Capabilities();
    if (!cap.indexedDraws || !cap.texturesRGBA8 || !cap.samplers || !cap.materialTemplates ||
        !cap.trackedUploads)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Engine.Selection.Reserve",
                                            "Graphics capabilities unsupported.");
    if (backend->Device().DeviceEpoch() == 0)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                            "Engine.Selection.Reserve",
                                            "Graphics device unavailable.");
    if (!req.scope.IsValid() || !worldContext.OwnsContentScope(req.scope))
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Engine.Selection.Reserve",
                                            "Invalid or unowned content scope.");
    if (!assets_->Access(req.scope).IsOpen())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                            "Engine.Selection.Reserve", "Content scope is closed.");
    PurgeClosedSelectionTickets(worldContext, sceneRenderer);
    std::uint32_t slot = UINT32_MAX;
    for (std::uint32_t i = 0; i < selectionTickets_.size(); ++i)
        if (!selectionTickets_[i].active) {
            slot = i;
            break;
        }
    if (slot == UINT32_MAX)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded,
                                            "Engine.Selection.Reserve",
                                            "Selection reservation bridge full.");
    RenderCore::GpuSelectionSpec spec{};
    spec.mesh = req.mesh;
    spec.meshKey = req.meshKey;
    spec.layoutRevision = req.layoutRevision;
    spec.slotCount = req.slotCount;
    spec.usedSlotMask = req.usedSlotMask;
    spec.materials = req.materials;
    spec.layout = req.layout;
    RenderCore::RenderSelectionId tempSel{};
    RenderCore::GpuSelectionTicket gpuTicket{};
    auto r = sceneRenderer.ReserveSelection(spec, req.scope, tempSel, gpuTicket);
    if (!r)
        return r;
    if (nextSelectionTicketGen_ == 0)
        nextSelectionTicketGen_ = 1;
    selectionTickets_[slot] = {true, nextSelectionTicketGen_++, req.scope, gpuTicket};
    outSel = tempSel;
    outTicket = {reinterpret_cast<std::uintptr_t>(this), slot, selectionTickets_[slot].generation};
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult RuntimeContentCoordinator::CommitSelection(
    GameMeshSelectionTicket ticket, const RuntimeContentStateView& state,
    const WorldContext& worldContext, Renderer::SceneRenderer& sceneRenderer) {
    if (visualThread_ != std::this_thread::get_id())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation,
                                            "Engine.Selection.Commit", "Owner thread required.");
    if (!state.graphicsInitialized || !assets_ || state.sessionState == SessionState::Terminated ||
        state.sessionState == SessionState::ShuttingDown || state.shutdownBeginReady ||
        worldContext.HasRetainedWorld())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                            "Engine.Selection.Commit", "Session or World closing.");
    if (!ticket.IsValid() || ticket.domain != reinterpret_cast<std::uintptr_t>(this) ||
        ticket.slot >= selectionTickets_.size())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Engine.Selection.Commit", "Invalid selection ticket.");
    auto& entry = selectionTickets_[ticket.slot];
    if (!entry.active || entry.generation != ticket.generation)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound,
                                            "Engine.Selection.Commit",
                                            "Selection ticket not found.");
    const auto scope = entry.scope;
    const auto gpu = entry.gpu;
    entry = {};
    if (!worldContext.OwnsContentScope(scope) || !assets_->Access(scope).IsOpen()) {
        (void)sceneRenderer.CancelSelection(gpu);
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                            "Engine.Selection.Commit", "Selection scope closed.");
    }
    return sceneRenderer.CommitSelection(gpu);
}

Core::RuntimeResult RuntimeContentCoordinator::CancelSelection(
    GameMeshSelectionTicket ticket, const RuntimeContentStateView& state,
    Renderer::SceneRenderer& sceneRenderer) {
    if (visualThread_ != std::this_thread::get_id())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation,
                                            "Engine.Selection.Cancel", "Owner thread required.");
    if (!state.graphicsInitialized || !assets_ || state.sessionState == SessionState::Terminated)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                            "Engine.Selection.Cancel", "Session unavailable.");
    if (!ticket.IsValid() || ticket.domain != reinterpret_cast<std::uintptr_t>(this) ||
        ticket.slot >= selectionTickets_.size())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Engine.Selection.Cancel", "Invalid selection ticket.");
    auto& entry = selectionTickets_[ticket.slot];
    if (!entry.active || entry.generation != ticket.generation)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound,
                                            "Engine.Selection.Cancel",
                                            "Selection ticket not found.");
    const auto gpu = entry.gpu;
    entry = {};
    return sceneRenderer.CancelSelection(gpu);
}

Core::RuntimeResult RuntimeContentCoordinator::ReleaseSelection(
    Asset::AssetScope scope, RenderCore::RenderSelectionId id, const RuntimeContentStateView& state,
    const WorldContext& worldContext, Renderer::SceneRenderer& sceneRenderer) {
    if (visualThread_ != std::this_thread::get_id())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation,
                                            "Engine.Selection.Release", "Owner thread required.");
    if (!state.graphicsInitialized || !assets_ || state.sessionState == SessionState::Terminated)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                            "Engine.Selection.Release", "Session unavailable.");
    if (!id.IsValid() || !scope.IsValid())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Engine.Selection.Release",
                                            "Invalid selection or scope.");
    if (!worldContext.OwnsContentScope(scope))
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                            "Engine.Selection.Release", "Unowned content scope.");
    return sceneRenderer.ReleaseSelection(id, scope);
}

Core::RuntimeResult RuntimeContentCoordinator::ReacquireSelection(
    Asset::AssetScope scope, RenderCore::RenderSelectionId id, GameMeshSelectionTicket& outTicket,
    const RuntimeContentStateView& state, const WorldContext& worldContext,
    Renderer::SceneRenderer& sceneRenderer, RenderBackend::IRenderBackend* backend) {
    if (visualThread_ != std::this_thread::get_id())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation,
                                            "Engine.Selection.Reacquire", "Owner thread required.");
    if (!state.graphicsInitialized || backend == nullptr || !assets_ ||
        state.sessionState == SessionState::Terminated ||
        state.sessionState == SessionState::ShuttingDown || state.shutdownBeginReady ||
        worldContext.HasRetainedWorld() || backend->Device().DeviceEpoch() == 0)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                            "Engine.Selection.Reacquire",
                                            "Session or device unavailable.");
    if (!id.IsValid() || !scope.IsValid() || !worldContext.OwnsContentScope(scope))
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Engine.Selection.Reacquire",
                                            "Invalid selection or scope.");
    if (!assets_->Access(scope).IsOpen())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                            "Engine.Selection.Reacquire",
                                            "Content scope is closed.");
    PurgeClosedSelectionTickets(worldContext, sceneRenderer);
    std::uint32_t slot = UINT32_MAX;
    for (std::uint32_t i = 0; i < selectionTickets_.size(); ++i)
        if (!selectionTickets_[i].active) {
            slot = i;
            break;
        }
    if (slot == UINT32_MAX)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded,
                                            "Engine.Selection.Reacquire",
                                            "Selection reservation bridge full.");
    RenderCore::GpuSelectionTicket gpuTicket{};
    auto r = sceneRenderer.ReacquireSelection(id, scope, gpuTicket);
    if (!r)
        return r;
    if (nextSelectionTicketGen_ == 0)
        nextSelectionTicketGen_ = 1;
    selectionTickets_[slot] = {true, nextSelectionTicketGen_++, scope, gpuTicket};
    outTicket = {reinterpret_cast<std::uintptr_t>(this), slot, selectionTickets_[slot].generation};
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult RuntimeContentCoordinator::QuerySelection(
    const GameVisualQuery& query, GameVisualObservation& output,
    const RuntimeContentStateView& state, const WorldContext& worldContext,
    const Renderer::SceneRenderer& sceneRenderer, RenderBackend::IRenderBackend* backend) const {
    if (visualThread_ != std::this_thread::get_id())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation,
                                            "Engine.Selection.Query", "Owner thread required.");
    const auto* world = worldContext.PopulationWorld();
    if (worldContext.HasRetainedWorld())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                            "Engine.Selection.Query", "World is closing.");
    const auto scope = query.sceneScope;
    if (!world || query.sessionGeneration != state.sessionGeneration ||
        query.world != world->Id() || query.worldGeneration != world->Generation() ||
        !scope.IsValid() || !worldContext.OwnsContentScope(scope) || !assets_ ||
        !assets_->Access(scope).IsOpen() || !query.selection.IsValid())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Engine.Selection.Query",
                                            "Query does not match the current population scope.");
    RenderCore::GpuSelectionInfo info{};
    auto descRes = sceneRenderer.DescribeSelection(query.selection, scope, info);
    if (!descRes)
        return descRes;
    GameVisualObservation observed;
    observed.sessionGeneration = state.sessionGeneration;
    observed.world = query.world;
    observed.worldGeneration = query.worldGeneration;
    observed.sceneScope = scope;
    observed.deviceEpoch = backend != nullptr ? backend->Device().DeviceEpoch() : 0;
    if (info.observation.state == RenderCore::RenderResidencyState::Failed) {
        observed.state = GameVisualState::Failed;
        observed.code = info.observation.code;
        observed.stage = static_cast<std::uint32_t>(info.observation.stage);
        observed.failingSlot = info.observation.failingSlot;
        observed.failingSection = info.observation.failingSection;
        observed.failingMaterial = info.observation.failingMaterial;
    }
    if (state.surfaceState == SurfaceState::Loaded && state.sceneRendererLoaded &&
        observed.deviceEpoch != 0) {
        RenderCore::RenderContentObservation lower{};
        auto result = sceneRenderer.QueryContent({scope, {{}, {}, query.selection}}, lower);
        if (!result)
            return result;
        if (lower.state == RenderCore::RenderContentState::Ready ||
            lower.state == RenderCore::RenderContentState::Failed ||
            lower.state == RenderCore::RenderContentState::Unavailable) {
            switch (lower.state) {
            case RenderCore::RenderContentState::Ready:
                observed.state = GameVisualState::Ready;
                break;
            case RenderCore::RenderContentState::Failed:
                observed.state = GameVisualState::Failed;
                break;
            case RenderCore::RenderContentState::Unavailable:
                observed.state = GameVisualState::Unavailable;
                break;
            default:
                break;
            }
            observed.code = lower.code;
            observed.stage = static_cast<std::uint32_t>(lower.stage);
            observed.frame = lower.frame;
            observed.deviceEpoch = lower.deviceEpoch;
            observed.surfaceGeneration = lower.surfaceGeneration;
            if (lower.state == RenderCore::RenderContentState::Failed) {
                observed.failingSlot = lower.failingSlot;
                observed.failingSection = lower.failingSection;
                observed.failingMaterial = lower.failingMaterial;
            }
        } else if (info.observation.state != RenderCore::RenderResidencyState::Failed) {
            switch (info.observation.state) {
            case RenderCore::RenderResidencyState::NotRequested:
                observed.state = GameVisualState::NotRequested;
                break;
            case RenderCore::RenderResidencyState::Loading:
            case RenderCore::RenderResidencyState::Resident:
                observed.state = GameVisualState::Loading;
                break;
            case RenderCore::RenderResidencyState::Unavailable:
                observed.state = GameVisualState::Unavailable;
                break;
            default:
                break;
            }
            observed.code = info.observation.code;
            observed.stage = static_cast<std::uint32_t>(info.observation.stage);
            observed.deviceEpoch = info.observation.deviceEpoch;
        }
    }
    output = observed;
    return Core::RuntimeResult::Success();
}

void RuntimeContentCoordinator::PurgeClosedSelectionTickets(
    const WorldContext& worldContext, Renderer::SceneRenderer& sceneRenderer) noexcept {
    if (!assets_)
        return;
    for (auto& entry : selectionTickets_)
        if (entry.active && (!worldContext.OwnsContentScope(entry.scope) ||
                             !assets_->Access(entry.scope).IsOpen())) {
            (void)sceneRenderer.CancelSelection(entry.gpu);
            entry = {};
        }
}

} // namespace JetEngine::EngineRuntime
