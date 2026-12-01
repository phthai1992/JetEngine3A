#include "EngineRuntime.h"

#include "ClassRegistry.h"
#include "FrameTime.h"
#include "LifecycleTransitionTable.h"
#include "ObjectTable.h"
#include "RenderScene.h"
#include "RenderSceneBuilder.h"
#include "SceneRenderer.h"
#include "ViewMatrices.h"
#include "WorldContext.h"
#include "GameContentStatus.h"
#include <thread>
#include "FramePacketPool.h"
#include "BoundedWorkExecutor.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <optional>
#if JETENGINE_ENABLE_THREAD_VALIDATION
#include <thread>
#endif
#include <utility>

namespace JetEngine::EngineRuntime {
namespace {

bool EndsRuntimeSession(Application::ReloadReason reason) noexcept {
    switch (reason) {
    case Application::ReloadReason::InitialLoad:
    case Application::ReloadReason::Resize:
    case Application::ReloadReason::RenderTargetChange:
    case Application::ReloadReason::SurfaceRecreated:
        return false;
    case Application::ReloadReason::Shutdown:
        return true;
    }
    return false;
}

} // namespace

class EngineRuntime::Impl final {
public:
    Impl(RenderBackend::IRenderBackend& backend, GameInstanceFactory factory,
         RuntimeSessionGeneration generation, RuntimeFailureInjection failureInjection,
         Asset::IAssetByteSource* bytes, const Asset::ProjectContentDesc* content,
         Asset::ProjectContentLimits contentLimits, IGameDiagnosticSink* observer,
         std::uint32_t preparationWorkers)
        : backend_(backend), factory_(factory), sessionGeneration_(generation),
          failureInjection_(failureInjection), preparationWorkers_(preparationWorkers),
          preparationExecutor_(preparationWorkers) {
        startupContent_ = content;
        byteSource_ = bytes;
        contentLimits_ = contentLimits;
        diagnosticObserver_ = observer;
        if (bytes && content) {
            contentLoader_ =
                std::make_unique<Asset::ProjectContentLoader>(*bytes, generation, contentLimits);
        }
        Record("Constructed");
    }

    Core::RuntimeResult Initialize(const Application::ApplicationLaunchDesc& launch) {
        if (auto result = ValidateOperation(LifecycleOperation::Initialize, "Initialize");
            !result) {
            return result;
        }
        Record("Initialize.Begin");
        if (source_ && source_->ResourceRequirements().planBytes > 4ULL * 1024 * 1024)
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::CapacityExceeded, "Source.Reservation",
                "Source plan reservation exceeds the aggregate cap.",
                Core::RuntimeResultSeverity::Recoverable));
        if (preparationWorkers_ > 2)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "Preparation.Workers",
                                                "Only zero, one or two workers are supported.");
        if (startupContent_ && !contentLoader_) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "Asset.Source",
                                                "Selected content requires a byte source.");
        }
        if (!objectTable_.IsUsable()) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InitializationFailed,
                                                "ObjectRuntime.Domain",
                                                "Registry domain space is exhausted.");
        }
        if (ConsumeFailure(RuntimeFailureStage::Initialize)) {
            return RollbackFailedInitialize(
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::InjectedFailure, "Initialize",
                                             "Automation injected a failure at Initialize."));
        }
        if (!launch.IsUsable()) {
            return RollbackFailedInitialize(
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Initialize",
                                             "Application launch descriptor is not usable."));
        }

        Record("EngineServices.Initialize");
        auto result = backend_.Device().Initialize();
        if (!result) {
            return RollbackFailedInitialize(result);
        }
        graphicsInitialized_ = true;
        Asset::AssetServiceLimits assetLimits;
        assetLimits.content = contentLimits_;
        assets_ = std::make_unique<Asset::AssetSessionService>(byteSource_, sessionGeneration_,
                                                               startupContent_, assetLimits);
        result = assets_->Initialize();
        if (!result)
            return RollbackFailedInitialize(result);
        result = assets_->OpenScope(sessionAssets_);
        if (!result)
            return RollbackFailedInitialize(result);
        worldContext_.SetAssetService(assets_.get());
        worldContext_.SetOperationDomain(objectTable_.Domain());
        worldContext_.SetDiagnostics(&gameDiagnosticSink_);
        sceneRenderer_.SetAssetService(assets_.get());
        sceneRenderer_.BindBackend(backend_);
        // The session's one snapshot buffer: capacity reserved to the cap
        // here and never released, so no frame -- including the first --
        // allocates to build the snapshot (research R6).
        renderScene_.items.reserve(RenderCore::kMaxItems);

        if ((!factory_ && !source_) || (factory_ && source_)) {
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::GameFailure, "GameInstance.Create",
                "Exactly one game factory or application source is required."));
        }
        GameInstancePtr provisional;
        try {
            result = source_ ? source_->Create(provisional) : Core::RuntimeResult::Success();
            if (!source_)
                provisional = factory_();
        } catch (...) {
            provisional.reset();
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::GameFailure, "GameInstance.Create",
                "Selected source or factory threw."));
        }
        if (!result) {
            provisional.reset(); // discard even a failed source's invalid provisional output
            return RollbackFailedInitialize(result);
        }
        if (!provisional) {
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::GameFailure, "GameInstance.Create",
                "The selected game factory returned no instance."));
        }
        gameInstance_ = std::move(provisional);

        deferred_ = gameInstance_->StartupPolicy() == WorldStartupPolicy::Deferred ||
                    (source_ && source_->BootOptions().policy == WorldStartupPolicy::Deferred);
        resourceProbe_ = source_ && source_->BootOptions().resourceProbe;
        componentProbe_ = source_ && source_->BootOptions().componentProbe;
        meshModelProbe_ = source_ && source_->BootOptions().meshModelProbe;
        Record("Game.Init");
        try {
            result = gameInstance_->OnInit(GameInstanceContext{
                sessionGeneration_, *Owner(), contentLoader_.get(), startupContent_,
                assets_->Access(sessionAssets_), objectTable_.Domain(), &gameDiagnosticSink_,
                &gameVisualSink_, &gameMeshSelectionSink_});
        } catch (...) {
            result = Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Game.Init",
                                                  "Game initialization threw.");
        }
        if (!result) {
            return RollbackFailedInitialize(result);
        }
        gameInitialized_ = true;
        sessionState_ = SessionState::Initialized;

        if (deferred_) {
            auto boot = gameInstance_->StartupContent();
            if (source_) {
                auto selected = source_->BootOptions();
                if (selected.rootKind == ContentRootKind::LevelDocument ||
                    (boot.rootKind == ContentRootKind::WorldDocument && !boot.world.IsValid()))
                    boot = selected;
            }
            startup_.world = boot.world;
            startup_.level = boot.level;
            startup_.rootKind = boot.rootKind;
            startup_.state = StartupState::Preparing;
            startupRequest_.world = boot.world;
            startupRequest_.level = boot.level;
            startupRequest_.rootKind = boot.rootKind;
            LevelRequestReceipt receipt;
            result = worldContext_.ReserveWorldRequest(
                receipt, boot.rootKind,
                boot.rootKind == ContentRootKind::LevelDocument ? boot.level : boot.world);
            if (!result)
                return RollbackFailedInitialize(result);
            startupRequest_.operation = receipt.operation;
            sessionState_ = SessionState::Running;
            publicationAllowed_ = true;
            Record("Initialize.Complete");
            Record("Startup.Preparing");
            return Core::RuntimeResult::Success();
        }
        World::WorldDesc startupWorld;
        try {
            startupWorld = gameInstance_->StartupWorld();
        } catch (...) {
            return RollbackFailedInitialize(
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "StartupWorld",
                                             "Startup descriptor callback threw."));
        }
        if (!startupWorld.IsUsable()) {
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidArgument, "StartupWorld",
                "The startup world descriptor is not usable."));
        }
        result = worldContext_.RequestOpenWorld(std::move(startupWorld));
        if (!result) {
            return RollbackFailedInitialize(result);
        }
        EnterPhase(FramePhase::WorldTransition);
        Record("WorldTransition.Begin");
        {
            result = worldContext_.ApplyPendingTransition(*gameInstance_, objectTable_.Control());
        }
        ClearPhase();
        if (!result) {
            return RollbackFailedInitialize(result);
        }

        if (worldContext_.CurrentWorld())
            Record("World.Open", Core::DiagnosticOutcome::Success, nullptr, true);
        sessionState_ = SessionState::Running;
        publicationAllowed_ = true;
        startup_.state = StartupState::Ready;
        Record("Initialize.Complete");
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult LoadRenderSurface(Application::ReloadReason reason,
                                          RenderBackend::RenderSurfaceDesc surface) {
        if (auto result = ValidateThread("LoadRenderSurface"); !result) {
            return result;
        }
        if (!surface.HasDrawableExtent()) {
            Record("LoadRenderSurface.Skipped", Core::DiagnosticOutcome::Skipped,
                   "Surface has zero drawable extent.");
            return Core::RuntimeResult::Success();
        }
        if (!IsTransitionAllowed(LifecycleOperation::LoadRenderSurface, sessionState_,
                                 surfaceState_) ||
            surface.generation == 0 || surface.generation <= surfaceGeneration_) {
            return Invalid("LoadRenderSurface",
                           "Initialized or Running, with a newer non-zero surface generation");
        }
        Record("LoadRenderSurface.Begin");
        if (ConsumeFailure(RuntimeFailureStage::LoadRenderSurface)) {
            return CleanupFailure(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InjectedFailure, "LoadRenderSurface",
                "Automation injected a failure at LoadRenderSurface."));
        }

        Record("GraphicsSurface.Load");
        auto result = backend_.Device().LoadRenderSurface(surface);
        if (!result) {
            return CleanupFailure(result);
        }
        surface_ = surface;
        surfaceGeneration_ = surface.generation;
        surfaceState_ = SurfaceState::Loaded;

        Record("SceneRenderer.SurfaceLoaded");
        result = sceneRendererLoaded_ ? sceneRenderer_.LoadSurface(surface_)
                                      : sceneRenderer_.Initialize(backend_, surface_);
        if (!result) {
            return CleanupFailure(result);
        }
        sceneRendererLoaded_ = true;
        (void)reason;
        Record("LoadRenderSurface.Complete");
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult Tick(double realDeltaSeconds, const Application::InputSnapshot& input) {
        if (auto result = ValidateOperation(LifecycleOperation::Tick, "Tick"); !result) {
            return result;
        }
        if (worldContext_.HasRetainedWorld() || worldPreparationRetained_)
            return Invalid("Tick", "release-ready content cleanup");
        if (!std::isfinite(realDeltaSeconds) || realDeltaSeconds < 0.0) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Tick",
                                                "Delta time must be finite and non-negative.");
        }
        const double scaledDelta = paused_ ? 0.0 : realDeltaSeconds * timeDilation_;
        if (!std::isfinite(scaledDelta)) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Tick",
                                                "Scaled delta time must be finite.",
                                                Core::RuntimeResultSeverity::Recoverable);
        }
        if (input.events.count > Application::kInputEventCapacity ||
            input.contactCount > Application::kInputContactCapacity) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Input",
                                                "Input counts exceed fixed storage.",
                                                Core::RuntimeResultSeverity::Recoverable);
        }
        if (committedInput_.inputEpoch && input.inputEpoch < committedInput_.inputEpoch) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition, "Input",
                                                "Input epoch predates the committed epoch.",
                                                Core::RuntimeResultSeverity::Recoverable);
        }
        EnterPhase(FramePhase::BeginFrame);
        Record("BeginFrame");
        EnterPhase(FramePhase::Input);
        // The commitment (FR-008, contract C10). By value, into storage the
        // session owns, at this phase and before anything else in the frame
        // reads input. After this line nothing the caller does to its own
        // value is observable by any reader in this frame -- which is what
        // turns "immutable for the frame" from a comment on a struct into a
        // property of the code.
        //
        // The engine interprets none of it and rewrites none of it, the
        // sequence included: a sample the producer did not refresh arrives
        // with the sequence it already had, so a repeat is recognisable as a
        // repeat without comparing a single value (FR-010, contract C15).
        committedInput_ = input;
        {
            char inputMessage[48] = {};
            (void)std::snprintf(inputMessage, sizeof(inputMessage), "sampleSequence=%llu",
                                static_cast<unsigned long long>(committedInput_.sampleSequence));
            Record("InputSnapshot", Core::DiagnosticOutcome::Success, inputMessage);
        }

        EnterPhase(FramePhase::WorldTransition);
        // The engine's other safe point: this phase runs before Tick, so no
        // traversal is in flight while a World is created or destroyed.
        const bool changingWorld = worldContext_.HasPendingRequest();
        if (changingWorld && worldContext_.CurrentWorld())
            Record("World.Close", Core::DiagnosticOutcome::Success, nullptr, true);
        auto transition = [this]() {
            if (deferred_ && (startup_.state == StartupState::Preparing || worldDesired_))
                return AdvanceStartup();
            auto result =
                worldContext_.ApplyPendingTransition(*gameInstance_, objectTable_.Control());
            return result ? worldContext_.AdvanceLevels(*gameInstance_) : result;
        }();
        if (candidateWorld_) {
            if (worldContext_.CandidateCommitCount() != candidateWorldCommit_) {
                if (worldDesired_)
                    worldContext_.WorldResult(worldDesired_->operation,
                                              ContentOperationState::Cancelled,
                                              Core::RuntimeResultCode::Cancelled);
                worldDesired_ = candidateWorld_;
                worldContext_.BlockLevelRequests(true);
            } else
                worldContext_.WorldResult(candidateWorld_->operation,
                                          ContentOperationState::Cancelled,
                                          Core::RuntimeResultCode::Cancelled);
            candidateWorld_.reset();
        }
        Record("WorldTransition",
               transition ? Core::DiagnosticOutcome::Success : Core::DiagnosticOutcome::Failure,
               transition ? nullptr : transition.Message().c_str());
        if (!transition) {
            publicationAllowed_ = false;
            RememberCleanupFailure(worldContext_.LastCleanupFailure());
            ClearPhase();
            return transition;
        }
        if (changingWorld && worldContext_.CurrentWorld())
            Record("World.Open", Core::DiagnosticOutcome::Success, nullptr, true);

        Application::FrameTime time{};
        time.realDeltaSeconds = realDeltaSeconds;
        time.deltaSeconds = scaledDelta;
        time.tickIndex = tickIndex_;
        time.frameIndex = frameIndex_;
        time.paused = paused_;
        EnterPhase(FramePhase::Tick);
        if (assets_) {
            auto completed = PrepareAssets();
            if (!completed) {
                ClearPhase();
                return completed;
            }
        }
        worldContext_.TickCurrentWorld(time);
        if (const auto* world = worldContext_.CurrentWorld()) {
            time.worldTimeSeconds = world->TimeSeconds();
        }
        Record("World.Tick");
        // The context references the *committed* member, never the caller's
        // argument: a game reading through the context and a game reading
        // through SessionInput() must be reading the same storage, or the two
        // could disagree inside one frame (FR-009, contract C10).
        auto gameResult = gameInstance_->OnTick(GameUpdateContext{
            time, committedInput_, worldContext_.CurrentWorld(), &gameDiagnosticSink_,
            worldContext_.CurrentWorld() ? worldContext_.Assets()
                                         : assets_->Access(sessionAssets_)});
        Record("Game.Tick",
               gameResult ? Core::DiagnosticOutcome::Success : Core::DiagnosticOutcome::Failure);
        if (!gameResult) {
            publicationAllowed_ = false;
            ClearPhase();
            return gameResult;
        }
        if (sessionState_ != SessionState::Running || worldContext_.HasRetainedWorld() ||
            worldPreparationRetained_) {
            publicationAllowed_ = false;
            ClearPhase();
            return Invalid("Tick", "a running session with release-ready ownership");
        }
        ++tickIndex_;

        EnterPhase(FramePhase::DeferredRelease);
        {
            // One of the engine's two safe points: this phase runs after Tick
            // and before Extract, so nothing is traversing object or entity
            // storage while it executes (contract C5).
            auto safePoint = objectTable_.Control().OpenApplyScope();
            // Step 1, ahead of the World release flush on purpose: an object
            // destroyed here whose destructor releases an entity has that
            // release applied by step 2, in this same frame rather than the
            // next (ADR-0011, contract C7).
            (void)objectTable_.Control().FlushPendingDestroy();
            Record("ObjectRelease");
            worldContext_.FlushCurrentWorldRelease();
            Record("DeferredRelease");
            // Last, always: the World must be fully settled before Extract
            // reads it.
            PrepareWorld();
            auto released = worldContext_.ReleaseLevels(*gameInstance_);
            if (!released) {
                publicationAllowed_ = false;
                ClearPhase();
                return released;
            }
            sceneRenderer_.CollectContent();
            if (resourceProbe_) {
                auto stats = sceneRenderer_.ResidencyStats();
                if (stats.heldUnclaimed != lastHeldUnclaimed_ ||
                    stats.fencedUnclaimed != lastFencedUnclaimed_) {
                    lastHeldUnclaimed_ = stats.heldUnclaimed;
                    lastFencedUnclaimed_ = stats.fencedUnclaimed;
                    char text[128]{};
                    std::snprintf(text, sizeof(text),
                                  "heldUnclaimed=%u;fencedUnclaimed=%u;tuples=%u",
                                  stats.heldUnclaimed, stats.fencedUnclaimed, stats.tuples);
                    RecordGameDiagnostic("Content.Retirement", text);
                }
            }
            Record("World.TransformSettle");
        }
        ClearPhase();
        publicationAllowed_ = true;
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult RenderFrame() {
        if (auto result = ValidateThread("RenderFrame"); !result) {
            return result;
        }
        if (!publicationAllowed_ || worldContext_.HasRetainedWorld() || worldPreparationRetained_) {
            Record("RenderFrame.Skipped", Core::DiagnosticOutcome::Skipped,
                   "Gameplay publication is unavailable.");
            return Core::RuntimeResult::Success();
        }
        if (!IsTransitionAllowed(LifecycleOperation::RenderFrame, sessionState_, surfaceState_) ||
            !surface_.IsUsable()) {
            EnterPhase(FramePhase::Present);
            Record("RenderFrame.Skipped", Core::DiagnosticOutcome::Skipped);
            ClearPhase();
            return Core::RuntimeResult::Success();
        }

        EnterPhase(FramePhase::Extract);
        {
            // The builder lives for exactly this phase, over the session's
            // one snapshot buffer. Begin() clears last frame's contents even
            // when the rest of the phase is skipped, so a frame with no
            // world -- or no resolvable viewpoint -- draws nothing rather
            // than redrawing a stale snapshot.
            RenderCore::RenderSceneBuilder builder(renderScene_);
            builder.Begin();
            renderScene_.scope = worldContext_.AssetScope();
            if (const World::World* world = worldContext_.CurrentWorld()) {
                const ViewpointDesc viewpoint = gameInstance_->CurrentViewpoint();
                Record("Game.CurrentViewpoint");
                Math::Mat4 viewpointWorld = Math::Mat4::Identity();
                // The extent is guarded before resolving -- a zero-sized
                // extent divides to an infinite or NaN aspect -- and
                // TryMakePerspective's non-finite rejection backs it up. An
                // invalid viewpoint entity fails the placement read, leaving
                // the identity view and an empty snapshot: a defined frame
                // that draws nothing, never an undefined view.
                if (surface_.HasDrawableExtent() &&
                    world->GetWorldMatrix(viewpoint.entity, viewpointWorld)) {
                    RenderCore::RenderView view{};
                    auto viewResult = RenderCore::TryMakeViewFromWorld(viewpointWorld, view.view);
                    auto projectionResult = RenderCore::TryMakePerspective(
                        viewpoint.verticalFovRadians,
                        static_cast<float>(surface_.width) / static_cast<float>(surface_.height),
                        viewpoint.nearPlane, viewpoint.farPlane, view.projection);
                    if (!viewResult || !projectionResult) {
                        Record("Extract.InvalidView", Core::DiagnosticOutcome::Skipped,
                               "Viewpoint failed numerical validation (NV1).");
                    } else {
                        builder.SetView(view);
                        builder.SetContentScopes(worldContext_.ContentScopes());
                        world->ExtractRenderScene(builder);
                        Record("World.ExtractRenderScene");
                        if (builder.DroppedCount()) {
                            ClearPhase();
                            return Core::RuntimeResult::Failure(
                                Core::RuntimeResultCode::CapacityExceeded, "Extract.Scene",
                                "Snapshot allocation failed; partial scene rejected.",
                                Core::RuntimeResultSeverity::Recoverable);
                        }
                        // FR-017: expose truncation until the content cutover.
                        char dropMessage[64] = {};
                        (void)std::snprintf(dropMessage, sizeof(dropMessage),
                                            "droppedItems=%llu;itemCount=%llu",
                                            static_cast<unsigned long long>(builder.DroppedCount()),
                                            static_cast<unsigned long long>(builder.ItemCount()));
                        Record("Extract.DroppedItems", Core::DiagnosticOutcome::Success,
                               dropMessage);
                    }
                }
            }
        }
        Record("Extract");

        EnterPhase(FramePhase::Render);
        if (resourceProbe_) {
            const auto slot = frameIndex_ % 2;
            heldPackets_[slot].Reset();
        }
        framePackets_.CollectReturned();
        RenderCore::ContentPin resourcePins;
        auto pinResult = sceneRenderer_.PinFrame(renderScene_, resourcePins, frameIndex_);
        if (!pinResult) {
            if (pinResult.Code() == Core::RuntimeResultCode::Unsupported) {
                RenderBackend::RenderFrameView emptyView{};
                emptyView.view = renderScene_.view.view;
                emptyView.projection = renderScene_.view.projection;
                emptyView.viewportWidth = surface_.width;
                emptyView.viewportHeight = surface_.height;
                emptyView.surfaceGeneration = surfaceGeneration_;
                emptyView.frameNumber = frameIndex_;
                emptyView.deviceEpoch = backend_.Device().DeviceEpoch();
                std::uint64_t ignoredSerial = 0;
                const auto probe =
                    backend_.Submitter().SubmitScene(emptyView, nullptr, 0, ignoredSerial);
                if (probe.status == RenderBackend::SubmitStatus::Skipped) {
                    EnterPhase(FramePhase::Present);
                    Record("FrameAcquire.Skipped", Core::DiagnosticOutcome::Skipped);
                    ClearPhase();
                    return Core::RuntimeResult::Success();
                }
                if (probe.status == RenderBackend::SubmitStatus::Failed) {
                    ClearPhase();
                    return probe.result;
                }
            }
            ClearPhase();
            return pinResult;
        }
        if (!framePackets_.Publish(
                renderScene_, sessionGeneration_,
                worldContext_.CurrentWorld() ? worldContext_.CurrentWorld()->Generation() : 0,
                frameIndex_, std::move(resourcePins), surfaceGeneration_)) {
            if (framePackets_.LastFailure() ==
                Private::FramePacketPool::PublishFailure::CapacityExceeded) {
                ClearPhase();
                return Core::RuntimeResult::Failure(
                    Core::RuntimeResultCode::CapacityExceeded, "FramePublication.Capacity",
                    "Packet reservation exceeded.", Core::RuntimeResultSeverity::Recoverable);
            }
            Record("FramePublication.Backpressure", Core::DiagnosticOutcome::Skipped);
            ClearPhase();
            return Core::RuntimeResult::Success();
        }
        auto packetLease = framePackets_.Acquire();
        if (!packetLease) {
            ClearPhase();
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                "FramePublication.Acquire",
                                                "Published packet unavailable.");
        }
        if (packetLease.Surface() != surfaceGeneration_) {
            ClearPhase();
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidTransition, "FramePublication.SurfaceEpoch",
                "Surface changed before consumption.", Core::RuntimeResultSeverity::Recoverable);
        }
        std::uint64_t submissionSerial = 0;
        const auto submit = sceneRenderer_.Render(packetLease.Scene(), frameIndex_,
                                                  submissionSerial, packetLease.Pins());
        if (submit.status == RenderBackend::SubmitStatus::Skipped) {
            EnterPhase(FramePhase::Present);
            Record("FrameAcquire.Skipped", Core::DiagnosticOutcome::Skipped);
            ClearPhase();
            return Core::RuntimeResult::Success();
        }
        if (submit.status != RenderBackend::SubmitStatus::Submitted) {
            ClearPhase();
            return submit.result;
        }
        Record("SceneRenderer.RenderFrame");

        EnterPhase(FramePhase::Present);
        if (packetLease.Pins() && submissionSerial) {
            auto pinned = sceneRenderer_.Submitted(packetLease.Pins(), submissionSerial);
            if (!pinned) {
                ClearPhase();
                return pinned;
            }
        }
        Record("Present");
        if (frameIndex_ % 120 == 0) {
            char packetMessage[96] = {};
            (void)std::snprintf(packetMessage, sizeof(packetMessage),
                                "age_us=%llu;backpressure=%llu;bytes=%llu",
                                static_cast<unsigned long long>(packetLease.AgeMicroseconds()),
                                static_cast<unsigned long long>(framePackets_.Backpressure()),
                                static_cast<unsigned long long>(framePackets_.StorageBytes()));
            Record("FramePublication", Core::DiagnosticOutcome::Success, packetMessage);
            if (diagnosticObserver_)
                diagnosticObserver_->Record("FramePublication", packetMessage);
        }
        const auto contentStats = sceneRenderer_.LastContentStats();
        char contentMessage[160] = {};
        (void)std::snprintf(contentMessage, sizeof(contentMessage),
                            "items=%llu;rendered=%llu;loading=%llu;batches=%llu",
                            static_cast<unsigned long long>(contentStats.items),
                            static_cast<unsigned long long>(contentStats.rendered),
                            static_cast<unsigned long long>(contentStats.loading),
                            static_cast<unsigned long long>(contentStats.batches));
        Record("Render.Content", Core::DiagnosticOutcome::Success, contentMessage);
        if (diagnosticObserver_ && frameIndex_ % 30 == 0)
            diagnosticObserver_->Record("Render.Content", contentMessage);
        if (resourceProbe_)
            heldPackets_[frameIndex_ % 2] = std::move(packetLease);
        ++frameIndex_;

        EnterPhase(FramePhase::EndFrame);
        Record("EndFrame");
        ClearPhase();
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult BeginShutdown() {
        if (auto result = ValidateThread("BeginShutdown"); !result) {
            return result;
        }
        shutdownBeginReady_ = false;
        if (!IsTransitionAllowed(LifecycleOperation::BeginShutdown, sessionState_, surfaceState_)) {
            // Only Terminated is disallowed; already-terminated shutdown is a
            // safe idempotent no-op, not a failure.
            return Core::RuntimeResult::Success();
        }
        for (auto& held : heldPackets_)
            held.Reset();
        if (!framePackets_.Drain())
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidTransition, "FramePublication.Drain",
                "A consumer lease remains outstanding.", Core::RuntimeResultSeverity::Recoverable);
        sessionState_ = SessionState::ShuttingDown;
        publicationAllowed_ = false;
        objectTable_.Control().BeginShutdown();
        if (assets_)
            (void)assets_->BeginShutdown();
        Record("BeginShutdown");
        // Failed OnInit may have completed rollback and released the game before
        // any opening was admitted. Only a retained owner can finish its plan.
        if (deferred_ && gameInstance_ &&
            (startup_.state == StartupState::Preparing || worldPreparationRetained_)) {
            auto drained = FinishWorldAttempt(false);
            if (!drained.releaseReady)
                return drained.result ? Invalid("World.Cancel", "release-ready preparation")
                                      : drained.result;
        }
        if (worldDesired_) {
            worldContext_.WorldResult(worldDesired_->operation, ContentOperationState::Cancelled,
                                      Core::RuntimeResultCode::Cancelled);
            worldDesired_.reset();
        }
        if (candidateWorld_) {
            worldContext_.WorldResult(candidateWorld_->operation, ContentOperationState::Cancelled,
                                      Core::RuntimeResultCode::Cancelled);
            candidateWorld_.reset();
        }
        Core::RuntimeResult result = Core::RuntimeResult::Success();
        if (graphicsInitialized_ && !graphicsIdleForShutdown_) {
            Record("Graphics.WaitIdle");
            result = backend_.Device().WaitIdle();
            graphicsIdleForShutdown_ = result.Succeeded();
            if (!result) {
                return result;
            }
        }
        if (gameInitialized_ && gameInstance_) {
            auto closed = CloseWorldOutsideTheFrame();
            RememberCleanupFailure(worldContext_.LastCleanupFailure());
            if (!closed.releaseReady)
                return closed.result;
            Record("World.Closed");
        }
        shutdownBeginReady_ = true;
        return shutdownFailure_;
    }

    Core::RuntimeResult UnloadRenderSurface(Application::ReloadReason reason) {
        if (auto result = ValidateThread("UnloadRenderSurface"); !result) {
            return result;
        }
        if (surfaceState_ != SurfaceState::Loaded) {
            return Core::RuntimeResult::Success();
        }
        if (!IsTransitionAllowed(LifecycleOperation::UnloadRenderSurface, sessionState_,
                                 surfaceState_)) {
            return Invalid("UnloadRenderSurface", "not Terminated, with a loaded surface");
        }

        const bool shutdown = EndsRuntimeSession(reason);
        Record("UnloadRenderSurface.Begin");
        if (!shutdown || !graphicsIdleForShutdown_) {
            Record("Graphics.WaitIdle");
            auto result = backend_.Device().WaitIdle();
            if (!result) {
                return result;
            }
        }
        Record("SceneRenderer.SurfaceUnloading");
        for (auto& held : heldPackets_)
            held.Reset();
        framePackets_.CollectReturned();
        sceneRenderer_.CollectContent();
        if (shutdown && !framePackets_.Drain()) {
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidTransition, "FramePublication.Drain",
                "A consumer lease remains outstanding.", Core::RuntimeResultSeverity::Recoverable);
        }
        sceneRenderer_.UnloadSurface(surface_.generation);
        Record("GraphicsSurface.Unload");
        backend_.Device().UnloadRenderSurface(surface_.generation);
        surfaceState_ = SurfaceState::None;
        surface_ = {};
        Record("UnloadRenderSurface.Complete");
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult FinalizeShutdown() {
        if (auto result = ValidateThread("FinalizeShutdown"); !result) {
            return result;
        }
        if (sessionState_ == SessionState::Terminated) {
            return shutdownFailure_;
        }

        Core::RuntimeResult firstFailure = BeginShutdown();
        // A failed wait establishes no completion. Keep resources intact for
        // retry, including the renderer's persistent buffers.
        if (!shutdownBeginReady_)
            return firstFailure;
        if (surfaceState_ == SurfaceState::Loaded) {
            auto unload = UnloadRenderSurface(Application::ReloadReason::Shutdown);
            if (!unload) {
                return unload;
            }
        }
        if (gameInitialized_ && gameInstance_ && !gameShutdownReady_) {
            Record("Game.Shutdown");
            auto cleanup = ShutdownGameChecked();
            RememberCleanupFailure(cleanup.result);
            if (!cleanup.releaseReady)
                return cleanup.result ? Invalid("Game.Shutdown", "release-ready session cleanup")
                                      : cleanup.result;
            gameShutdownReady_ = true;
        }
        // Provider/game borrows are no longer usable. Drain remaining captured
        // CPU/IO work before destroying the session that originated it.
        if (assets_) {
            auto drained = assets_->Drain();
            if (!drained)
                return drained;
        }
        gameInstance_.reset();
        gameInitialized_ = false;
        objectTable_.Control().DestroyAll();
        objectTable_.Control().CloseRegistrations();
        if (graphicsInitialized_) {
            // Renderer-owned GPU resources are released strictly before the
            // graphics device is shut down.
            sceneRenderer_.CollectContent();
            if (!sceneRenderer_.Shutdown()) {
                graphicsIdleForShutdown_ = false;
                auto failure = Core::RuntimeResult::Failure(
                    Core::RuntimeResultCode::InvalidTransition, "Renderer.Drain",
                    "Held content pins or incomplete fences block shutdown.",
                    Core::RuntimeResultSeverity::Recoverable);
                RememberCleanupFailure(failure);
                return failure;
            }
            sceneRendererLoaded_ = false;
            selectionTickets_ = {};
            Record("EngineServices.Finalize");
            if (assets_) {
                auto drained = assets_->Shutdown();
                if (!drained)
                    return drained;
                worldContext_.SetAssetService(nullptr);
                assets_.reset();
                sessionAssets_ = {};
            }
            sceneRenderer_.SetAssetService(nullptr);
            backend_.Device().Shutdown();
            graphicsInitialized_ = false;
        }
        sessionState_ = SessionState::Terminated;
        Record("FinalizeShutdown");
        return shutdownFailure_;
    }

    Core::RuntimeResult RequestOpenWorld(World::WorldDesc desc) {
        if (auto result =
                ValidateOperation(LifecycleOperation::RequestOpenWorld, "RequestOpenWorld");
            !result) {
            return result;
        }
        if (deferred_)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                                "World.Request",
                                                "Saved content requires an explicit World AssetId.",
                                                Core::RuntimeResultSeverity::Recoverable);
        return worldContext_.RequestOpenWorld(std::move(desc));
    }

    Core::RuntimeResult RequestOpenWorld(Asset::AssetId id, LevelRequestReceipt& out) {
        return RequestOpenContent(ContentRootKind::WorldDocument, id, out);
    }
    Core::RuntimeResult RequestOpenLevel(Asset::AssetId id, LevelRequestReceipt& out) {
        return RequestOpenContent(ContentRootKind::LevelDocument, id, out);
    }
    Core::RuntimeResult RequestOpenContent(ContentRootKind kind, Asset::AssetId id,
                                           LevelRequestReceipt& out) {
        if (auto r = ValidateThread("World.Request"); !r)
            return r;
        auto reject = [](Core::RuntimeResultCode c) {
            return Core::RuntimeResult::Failure(c, "World.Request",
                                                "World content request rejected.",
                                                Core::RuntimeResultSeverity::Recoverable);
        };
        if (!deferred_ || kind != startup_.rootKind)
            return reject(Core::RuntimeResultCode::Unsupported);
        if (sessionState_ != SessionState::Running || worldContext_.HasRetainedWorld() ||
            worldPreparationRetained_)
            return reject(Core::RuntimeResultCode::InvalidTransition);
        if (!id.IsValid())
            return reject(Core::RuntimeResultCode::InvalidArgument);
        if (startupContent_) {
            bool found = false;
            for (const auto& f : startupContent_->Files())
                if (f.payload.id == id && f.payload.kind == (kind == ContentRootKind::LevelDocument
                                                                 ? Asset::AssetKind::LevelDocument
                                                                 : Asset::AssetKind::WorldDocument))
                    found = true;
            if (!found)
                return reject(Core::RuntimeResultCode::NotFound);
        }
        auto matches = [&](const ContentOpeningRequest& request) {
            return request.rootKind == kind &&
                   (kind == ContentRootKind::LevelDocument ? request.level : request.world) == id;
        };
        auto& pending = worldContext_.IsCandidate() ? candidateWorld_ : worldDesired_;
        if (pending && matches(*pending)) {
            out = {pending->operation, LevelRequestDisposition::Coalesced};
            return Core::RuntimeResult::Success();
        }
        // Candidate same-root opens reserve their own transaction token. They
        // become eligible only after publication, or cancel with that candidate.
        if (!worldContext_.IsCandidate() && !pending && startup_.state == StartupState::Preparing &&
            matches(startupRequest_)) {
            out = {startupRequest_.operation, LevelRequestDisposition::Coalesced};
            return Core::RuntimeResult::Success();
        }
        if (kind == ContentRootKind::WorldDocument && !pending &&
            startup_.state == StartupState::Ready && startup_.world == id &&
            worldContext_.CurrentWorld()) {
            out = {{}, LevelRequestDisposition::AlreadyAtTarget};
            return Core::RuntimeResult::Success();
        }
        LevelRequestReceipt receipt;
        auto r = worldContext_.ReserveWorldRequest(receipt, kind, id);
        if (!r)
            return r;
        if (pending)
            worldContext_.WorldResult(pending->operation, ContentOperationState::Cancelled,
                                      Core::RuntimeResultCode::Cancelled);
        ContentOpeningRequest request;
        request.rootKind = kind;
        if (kind == ContentRootKind::LevelDocument)
            request.level = id;
        else
            request.world = id;
        request.operation = receipt.operation;
        pending = request;
        if (worldContext_.IsCandidate())
            candidateWorldCommit_ = worldContext_.CandidateCommitCount();
        else
            worldContext_.BlockLevelRequests(true);
        out = receipt;
        return Core::RuntimeResult::Success();
    }

    GameCleanupResult FinishWorldAttempt(bool committed) try {
        worldFinishCommitted_ = committed;
        auto r = gameInstance_->FinishOpeningPreparation(startupRequest_, committed);
        worldPreparationRetained_ = !r.releaseReady;
        if (!r.releaseReady)
            return r;
        if (assets_ && worldPrepareScope_.IsValid()) {
            auto closed = assets_->CloseScope(worldPrepareScope_);
            if (!closed) {
                worldPreparationRetained_ = true;
                return {closed, false};
            }
            worldPrepareScope_ = {};
        }
        return r;
    } catch (...) {
        worldPreparationRetained_ = true;
        return {Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "World.Drain",
                                             "Preparation drain threw."),
                false};
    }

    Core::RuntimeResult AdvanceStartup() {
        if (worldDesired_) {
            auto cancelled = worldContext_.CancelPreparations(*gameInstance_);
            if (!cancelled.releaseReady)
                return cancelled.result;
            if (startup_.state == StartupState::Preparing) {
                auto closed = FinishWorldAttempt(false);
                if (!closed.releaseReady)
                    return closed.result ? Invalid("World.Cancel", "release-ready preparation")
                                         : closed.result;
                worldContext_.WorldResult(startupRequest_.operation,
                                          ContentOperationState::Cancelled,
                                          Core::RuntimeResultCode::Cancelled);
            }
            startupRequest_ = *worldDesired_;
            worldDesired_.reset();
            startup_ = {StartupState::Preparing, startupRequest_.world,
                        Core::RuntimeResultCode::Success, startupRequest_.level,
                        startupRequest_.rootKind};
        }
        if (!worldPrepareScope_.IsValid()) {
            auto opened = assets_->OpenScope(worldPrepareScope_);
            if (!opened) {
                startup_.state = StartupState::Failed;
                startup_.code = opened.Code();
                worldContext_.WorldResult(startupRequest_.operation, ContentOperationState::Failed,
                                          opened.Code());
                worldContext_.BlockLevelRequests(false);
                return Core::RuntimeResult::Success();
            }
        }
        worldContext_.WorldResult(startupRequest_.operation, ContentOperationState::Running,
                                  Core::RuntimeResultCode::Success);
        LevelOperationStatus status;
        status.operation = startupRequest_.operation;
        Core::RuntimeResult prepared = Core::RuntimeResult::Success();
        try {
            if (startupRequest_.rootKind != ContentRootKind::WorldDocument) {
                if (!startupRequest_.IsValid())
                    prepared = Core::RuntimeResult::Failure(
                        Core::RuntimeResultCode::InvalidArgument, "Startup.Root",
                        "Invalid tagged Level root.", Core::RuntimeResultSeverity::Recoverable);
                if (prepared && startupContent_) {
                    bool found = false;
                    for (const auto& file : startupContent_->Files())
                        if (file.payload.id == startupRequest_.level &&
                            file.payload.kind == Asset::AssetKind::LevelDocument)
                            found = true;
                    if (!found)
                        prepared = Core::RuntimeResult::Failure(
                            Core::RuntimeResultCode::NotFound, "Startup.Root",
                            "Included Level root required.",
                            Core::RuntimeResultSeverity::Recoverable);
                }
            }
            if (prepared)
                prepared = gameInstance_->AdvanceOpeningPreparation(
                    startupRequest_, assets_->Access(worldPrepareScope_), status);
        } catch (...) {
            prepared = Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                    "Startup.Preflight", "Preparation threw.",
                                                    Core::RuntimeResultSeverity::Recoverable);
        }
        if (prepared && (status.operation != startupRequest_.operation ||
                         (status.actual != LevelActualState::Loaded &&
                          status.actual != LevelActualState::Loading)))
            prepared = Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::DataInvalid, "Startup.Preflight",
                "Stale operation or invalid readiness.", Core::RuntimeResultSeverity::Recoverable);
        if (prepared)
            prepared = ValidateContentMemory(gameInstance_->ContentMemory());
        if (prepared && status.actual != LevelActualState::Loaded)
            return Core::RuntimeResult::Success();
        if (prepared)
            prepared = worldContext_.ValidatePreparedOpening(*gameInstance_, startupRequest_);
        if (prepared) {
            worldContext_.PreparedWorld(startupRequest_);
            try {
                auto desc = gameInstance_->StartupWorld();
                prepared = worldContext_.RequestOpenWorld(std::move(desc));
                if (prepared)
                    prepared = worldContext_.ApplyPendingTransition(*gameInstance_,
                                                                    objectTable_.Control());
            } catch (...) {
                prepared = Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                        "Startup.Activation", "Activation threw.",
                                                        Core::RuntimeResultSeverity::Recoverable);
            }
        }
        if (!prepared) {
            startup_.state = StartupState::Failed;
            startup_.code = prepared.Code();
            Record("Startup.Failed", Core::DiagnosticOutcome::Failure, prepared.Message().c_str(),
                   true);
            worldContext_.WorldResult(startupRequest_.operation, ContentOperationState::Failed,
                                      prepared.Code(), prepared.Stage());
            if (worldContext_.HasRetainedWorld()) {
                RememberCleanupFailure(worldContext_.LastCleanupFailure());
                return prepared;
            }
            auto drained = FinishWorldAttempt(false);
            if (!drained.releaseReady)
                return drained.result ? Invalid("Startup.Drain", "release-ready preparation")
                                      : drained.result;
            worldContext_.BlockLevelRequests(false);
            return Core::RuntimeResult::Success();
        }
        auto drained = FinishWorldAttempt(true);
        if (!drained.releaseReady)
            return drained.result ? Invalid("Startup.Drain", "release-ready preparation")
                                  : drained.result;
        worldContext_.SetContentRoot(startupRequest_);
        worldContext_.WorldResult(startupRequest_.operation,
                                  drained.result ? ContentOperationState::Succeeded
                                                 : ContentOperationState::Failed,
                                  drained.result.Code(), drained.result.Stage());
        worldContext_.BlockLevelRequests(false);
        // Safe release is independent of a reported cleanup error. The complete
        // World is playable, but the request must never fabricate success.
        startup_.state = StartupState::Ready;
        startup_.code = drained.result.Code();
        Record("Startup.Ready",
               drained.result ? Core::DiagnosticOutcome::Success : Core::DiagnosticOutcome::Failure,
               drained.result ? nullptr : drained.result.Message().c_str(), true);
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult RetryContentCleanup() {
        if (auto r = ValidateThread("Content.Retry"); !r)
            return r;
        if (sessionState_ != SessionState::Running)
            return Invalid("Content.Retry", "a running session");
        for (auto& held : heldPackets_)
            held.Reset();
        framePackets_.CollectReturned();
        if (assets_)
            (void)assets_->Pump();
        sceneRenderer_.CollectContent();
        if (worldContext_.HasRetainedWorld()) {
            EnterPhase(FramePhase::WorldTransition);
            auto r = worldContext_.RetryLevels(*gameInstance_, objectTable_.Control());
            ClearPhase();
            if (!r)
                return r;
            if (worldContext_.HasRetainedWorld()) {
                auto closed = CloseWorldOutsideTheFrame(WorldCloseReason::StartupFailed);
                if (!closed.releaseReady)
                    return closed.result ? Invalid("Content.Retry", "release-ready World")
                                         : closed.result;
            }
        }
        if (worldPreparationRetained_) {
            auto r = FinishWorldAttempt(worldFinishCommitted_);
            if (!r.releaseReady)
                return r.result ? Invalid("Content.Retry", "release-ready preparation") : r.result;
            if (worldFinishCommitted_) {
                startup_.state = StartupState::Ready;
                startup_.code = r.result.Code();
                worldContext_.SetContentRoot(startupRequest_);
                worldContext_.WorldResult(startupRequest_.operation,
                                          r.result ? ContentOperationState::Succeeded
                                                   : ContentOperationState::Failed,
                                          r.result.Code(), r.result.Stage());
            }
        }
        publicationAllowed_ = true;
        worldContext_.BlockLevelRequests(false);
        return Core::RuntimeResult::Success();
    }
    StartupStatus GetStartupStatus() const noexcept {
        return startup_;
    }
    ContentResourceStatistics ContentResources() const noexcept {
        ContentResourceStatistics s;
        if (gameInstance_)
            s.memory = gameInstance_->ContentMemory();
        auto residency = sceneRenderer_.ResidencyStats();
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
        if (backend_.Diagnostics().QueryResourceStats(gpu)) {
            s.gpuAllocated = gpu.allocatedBytes;
            s.gpuRetiring = gpu.retiringBytes;
            s.submitted = gpu.submittedSerial;
            s.completed = gpu.completedSerial;
        }
        for (const auto& held : heldPackets_)
            s.heldPackets += bool(held);
        return s;
    }
    Core::RuntimeResult ContentRetention(GameContentRetentionObservation& out) const {
        if (auto r = ValidateThread("Content.Retention"); !r)
            return r;
        GameContentRetentionObservation obs{};
        obs.sessionGeneration = sessionGeneration_;
        obs.deviceEpoch = graphicsInitialized_ ? backend_.Device().DeviceEpoch() : 0;
        if (assets_) {
            Asset::AssetRetentionObservation assetObs{};
            auto ar = assets_->ObserveRetention(assetObs);
            if (!ar)
                return ar;
            obs.cpuAllocatedBytes = assetObs.allocatedBytes;
            obs.cpuMetadataBytes = assetObs.metadataBytes;
            obs.demands = assets_->Stats().demands;
            for (std::uint32_t i = 0;
                 i < assetObs.entryCount && obs.entryCount < obs.entries.size(); ++i) {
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
                    item.reasons |=
                        static_cast<std::uint32_t>(GameContentRetentionReason::Retiring);
                obs.reasons |= item.reasons;
                obs.currentBytes += item.currentBytes;
                obs.retiringBytes += item.retiringBytes;
                obs.entries[obs.entryCount++] = item;
            }
        }
        RenderCore::GpuRetentionObservation gpuObs{};
        auto gr = sceneRenderer_.ObserveResidencyRetention(gpuObs);
        if (!gr)
            return gr;
        obs.claims = gpuObs.stats.claims;
        obs.tuples = gpuObs.stats.tuples;
        obs.submittedWatermark = gpuObs.submittedWatermark;
        obs.completedWatermark = gpuObs.completedWatermark;
        obs.gpuAllocatedBytes = gpuObs.gpuAllocatedBytes;
        obs.gpuRetiringBytes = gpuObs.gpuRetiringBytes;
        for (const auto& held : heldPackets_)
            obs.heldPackets += bool(held);
        if (obs.heldPackets > 0)
            obs.reasons |= static_cast<std::uint32_t>(GameContentRetentionReason::HeldPacket);
        RenderBackend::RenderResourceStats gpuStats{};
        if (graphicsInitialized_ && backend_.Diagnostics().QueryResourceStats(gpuStats)) {
            obs.submittedWatermark = std::max(obs.submittedWatermark, gpuStats.submittedSerial);
            obs.completedWatermark = gpuStats.completedSerial;
            obs.gpuAllocatedBytes = gpuStats.allocatedBytes;
            obs.gpuRetiringBytes = gpuStats.retiringBytes;
        }
        for (std::uint32_t i = 0; i < gpuObs.entryCount && obs.entryCount < obs.entries.size();
             ++i) {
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
                item.reasons |=
                    static_cast<std::uint32_t>(GameContentRetentionReason::ReusableCache);
            if (RenderCore::HasReason(g.reasons, RenderCore::GpuRetentionReason::Retiring))
                item.reasons |= static_cast<std::uint32_t>(GameContentRetentionReason::Retiring);
            if (RenderCore::HasReason(g.reasons, RenderCore::GpuRetentionReason::PendingUpload))
                item.reasons |=
                    static_cast<std::uint32_t>(GameContentRetentionReason::PendingUpload);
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
    Core::RuntimeResult DrainContent(std::uint64_t targetSubmission, bool waitIdle) {
        if (auto r = ValidateThread("Content.Drain"); !r)
            return r;
        for (auto& held : heldPackets_)
            held.Reset();
        if (!framePackets_.Drain()) {
            sceneRenderer_.CollectContent();
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidTransition, "FramePublication.Drain",
                "A consumer lease remains outstanding.", Core::RuntimeResultSeverity::Recoverable);
        }
        RenderBackend::RenderResourceStats gpu{};
        if (graphicsInitialized_ && backend_.Diagnostics().QueryResourceStats(gpu)) {
            const auto watermark = targetSubmission > 0 ? targetSubmission : gpu.submittedSerial;
            if (watermark > 0 && gpu.completedSerial < watermark) {
                if (waitIdle) {
                    auto waited = backend_.Device().WaitIdle();
                    if (!waited) {
                        sceneRenderer_.CollectContent();
                        return waited;
                    }
                    (void)backend_.Diagnostics().QueryResourceStats(gpu);
                }
                if (gpu.completedSerial < watermark) {
                    sceneRenderer_.CollectContent();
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
        sceneRenderer_.TrimContent();
        if (assets_) {
            auto trimmed = assets_->TrimCache();
            if (!trimmed)
                return trimmed;
            if (assets_->Stats().pending > 0)
                return Core::RuntimeResult::Failure(
                    Core::RuntimeResultCode::InvalidTransition, "Content.Drain",
                    "Pending CPU preparation or cancellation remains.",
                    Core::RuntimeResultSeverity::Recoverable);
        }
        if (sceneRenderer_.HasPins())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                "Content.Drain", "Held packet content pins remain.",
                                                Core::RuntimeResultSeverity::Recoverable);
        if (targetSubmission > 0 && sceneRenderer_.ResidencyStats().fencedUnclaimed > 0)
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "Content.Drain");
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult TrimContentCache() {
        if (auto r = ValidateThread("Content.Trim"); !r)
            return r;
        for (auto& held : heldPackets_)
            held.Reset();
        framePackets_.CollectReturned();
        sceneRenderer_.TrimContent();
        return assets_ ? assets_->TrimCache() : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult RequestLevel(std::uint32_t slot, LevelTarget target,
                                     LevelRequestReceipt& out) {
        if (auto r = ValidateThread("Level.Request"); !r)
            return r;
        if (sessionState_ != SessionState::Running)
            return Invalid("Level.Request", "a running session");
        return worldContext_.RequestLevel(slot, target, out);
    }
    Core::RuntimeResult LevelStatus(std::uint32_t slot, LevelOperationStatus& out) const {
        if (auto r = ValidateThread("Level.Status"); !r)
            return r;
        return worldContext_.LevelStatus(slot, out);
    }
    Core::RuntimeResult LevelStatus(ContentOperationId id, LevelOperationStatus& out) const {
        if (auto r = ValidateThread("Level.Status"); !r)
            return r;
        return worldContext_.LevelStatus(id, out);
    }
    Core::RuntimeResult ValidateStreamAsset(Asset::AssetId asset) const {
        auto reject = [](Core::RuntimeResultCode code) {
            return Core::RuntimeResult::Failure(code, "Level.Asset",
                                                "Included Level-root asset required.",
                                                Core::RuntimeResultSeverity::Recoverable);
        };
        if (!asset.IsValid())
            return reject(Core::RuntimeResultCode::InvalidArgument);
        if (startup_.rootKind != ContentRootKind::LevelDocument || !startupContent_)
            return reject(Core::RuntimeResultCode::Unsupported);
        for (const auto& file : startupContent_->Files())
            if (file.payload.id == asset)
                return file.payload.kind == Asset::AssetKind::LevelDocument
                           ? Core::RuntimeResult::Success()
                           : reject(Core::RuntimeResultCode::InvalidArgument);
        return reject(Core::RuntimeResultCode::NotFound);
    }
    Core::RuntimeResult RequestStreamLevel(Asset::AssetId asset, LevelTarget target,
                                           LevelRequestReceipt& out) {
        if (auto r = ValidateThread("Level.Request"); !r)
            return r;
        if (sessionState_ != SessionState::Running)
            return Invalid("Level.Request", "a running session");
        if (auto r = ValidateStreamAsset(asset); !r)
            return r;
        return worldContext_.RequestStreamLevel(asset, target, out);
    }
    Core::RuntimeResult StreamLevelStatus(Asset::AssetId asset, LevelOperationStatus& out) const {
        if (auto r = ValidateThread("Level.Status"); !r)
            return r;
        if (!worldContext_.CurrentWorld() && !worldContext_.IsCandidate())
            return Invalid("Level.Status", "a published or candidate World");
        if (auto r = ValidateStreamAsset(asset); !r)
            return r;
        return worldContext_.StreamLevelStatus(asset, out);
    }
    Core::RuntimeResult LevelDescriptor(std::uint32_t slot, InitialLevelDesc& out,
                                        std::uint64_t& rank) const {
        if (auto r = ValidateThread("Level.Descriptor"); !r)
            return r;
        return worldContext_.LevelDescriptor(slot, out, rank);
    }
    [[nodiscard]] World::World* CurrentWorld() noexcept {
        return worldContext_.CurrentWorld();
    }
    std::size_t LastExtractedItemCount() const noexcept {
        return renderScene_.items.size();
    }
    std::size_t LastRenderedItemCount() const noexcept {
        return static_cast<std::size_t>(sceneRenderer_.LastContentStats().rendered);
    }
    Asset::AssetServiceStats AssetStats() const noexcept {
        return assets_ ? assets_->Stats() : Asset::AssetServiceStats{};
    }
    std::size_t RenderContentMetadataBytes() const noexcept {
        return sceneRenderer_.ContentMetadataBytes();
    }

    [[nodiscard]] ObjectRuntime::ObjectAccess Objects() noexcept {
        return objectTable_.Access();
    }
    [[nodiscard]] ObjectRuntime::ClassRegistry& Classes() noexcept {
        return classRegistry_;
    }

    void SetPaused(bool paused) noexcept {
        paused_ = paused;
    }
    Core::RuntimeResult SetTimeDilation(double dilation) {
        if (auto result = ValidateThread("SetTimeDilation"); !result) {
            return result;
        }
        if (!std::isfinite(dilation)) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "SetTimeDilation", "Time dilation must be finite.",
                                                Core::RuntimeResultSeverity::Recoverable);
        }
        timeDilation_ = dilation < 0.0 ? 0.0 : dilation;
        return Core::RuntimeResult::Success();
    }

    [[nodiscard]] SessionState Session() const noexcept {
        return sessionState_;
    }
    [[nodiscard]] SurfaceState Surface() const noexcept {
        return surfaceState_;
    }
    [[nodiscard]] const Application::InputSnapshot& CurrentInput() const noexcept {
        return committedInput_;
    }

    [[nodiscard]] bool CanTick() const noexcept {
        return sessionState_ == SessionState::Running && !worldContext_.HasRetainedWorld() &&
               !worldPreparationRetained_;
    }
    [[nodiscard]] bool CanRender() const noexcept {
        return CanTick() && publicationAllowed_ && surfaceState_ == SurfaceState::Loaded;
    }

    [[nodiscard]] RuntimeSessionGeneration SessionGeneration() const noexcept {
        return sessionGeneration_;
    }
    [[nodiscard]] std::uint64_t SurfaceGeneration() const noexcept {
        return surfaceGeneration_;
    }
    [[nodiscard]] std::uint64_t GameWorldId() const noexcept {
        const auto* world = worldContext_.CurrentWorld();
        return world ? world->Id().Value() : 0;
    }
    [[nodiscard]] const Core::DiagnosticRecorder& Diagnostics() const noexcept {
        return diagnostics_;
    }

    // Stamped with the same session, surface, world, and executing-phase
    // context as an engine-authored event -- a game cannot claim a phase it
    // did not run in -- but flagged game-authored so consumers never mistake
    // it for an engine lifecycle stage.
    void RecordGameDiagnostic(const char* stage, const char* message,
                              bool critical = false) noexcept {
        if (diagnosticObserver_) {
            if (critical)
                diagnosticObserver_->RecordCritical(stage, message);
            else
                diagnosticObserver_->Record(stage, message);
        }

        // The component opt-in also observes existing opening/census context.
        // Those legacy single records exceed Core's 95-byte cap. Preserve their
        // ordinary protocol outside this opt-in; retain complete ASCII context
        // here in a separate, bounded group namespace. No Core capacity grows.
        if ((componentProbe_ || meshModelProbe_) && stage && message && std::strlen(message) > 95 &&
            (!std::strcmp(stage, "Content.Operation") || !std::strcmp(stage, "Play.Census"))) {
            char payload[576]{};
            const auto length =
                std::snprintf(payload, sizeof(payload), "stage=%s;message=%s", stage, message);
            bool valid = length > 0 && length < static_cast<int>(sizeof(payload)) &&
                         nextProbeContext_ != UINT64_MAX;
            if (valid)
                for (int i = 0; i < length; ++i)
                    if (static_cast<unsigned char>(payload[i]) < 32 ||
                        static_cast<unsigned char>(payload[i]) > 126) {
                        valid = false;
                        break;
                    }
            if (!valid) {
                Record("Probe.ContextLoss", Core::DiagnosticOutcome::Failure,
                       "Unrepresentable or exhausted probe context");
                return;
            }
            const auto serial = nextProbeContext_++;
            const auto count = (static_cast<unsigned>(length) + 47) / 48;
            const auto partRetention = componentProbe_ ? Core::DiagnosticRetentionClass::Critical
                                                       : Core::DiagnosticRetentionClass::Ordinary;
            for (unsigned part = 0; part < count; ++part) {
                char text[96]{};
                const auto offset = part * 48;
                const auto bytes = std::min(48u, static_cast<unsigned>(length) - offset);
                std::snprintf(text, sizeof(text), "g=%llx:%llx;p=%u/%u;%.*s",
                              static_cast<unsigned long long>(objectTable_.Domain()),
                              static_cast<unsigned long long>(serial), part, count,
                              static_cast<int>(bytes), payload + offset);
                diagnostics_.Record("Probe.ContextPart", Core::DiagnosticOutcome::Success,
                                    sessionGeneration_, surfaceGeneration_, text,
                                    currentPhase_ ? FramePhaseName(*currentPhase_) : "",
                                    worldContext_.Generation(), true, partRetention);
            }
            return;
        }

        const bool legacyLongContext =
            !critical && stage && message && std::strlen(message) > 95 &&
            (!std::strcmp(stage, "Content.Operation") || !std::strcmp(stage, "Play.Census"));
        const auto retentionClass =
            legacyLongContext
                ? Core::DiagnosticRetentionClass::Ordinary
                : (critical || (currentPhase_ && *currentPhase_ == FramePhase::WorldTransition)
                       ? Core::DiagnosticRetentionClass::Critical
                       : Core::DiagnosticRetentionClass::Automatic);
        diagnostics_.Record(stage != nullptr ? stage : "Game.Diagnostic",
                            Core::DiagnosticOutcome::Success, sessionGeneration_,
                            surfaceGeneration_, message,
                            currentPhase_ ? FramePhaseName(*currentPhase_) : "",
                            worldContext_.Generation(), /*gameAuthored=*/true, retentionClass);
    }

    // The engine's implementation of the game-facing diagnostic seat. Kept as
    // a separate object so IGameInstance.h needs no EngineRuntime declaration
    // and stays free of every graphics type.
    class GameDiagnosticSink final : public IGameDiagnosticSink {
    public:
        explicit GameDiagnosticSink(Impl& impl) noexcept : impl_(impl) {
        }
        void Record(const char* stage, const char* message) noexcept override {
            impl_.RecordGameDiagnostic(stage, message);
        }
        void RecordCritical(const char* stage, const char* message) noexcept override {
            impl_.RecordGameDiagnostic(stage, message, true);
        }

    private:
        Impl& impl_;
    };
    class GameVisualSink final : public IGameVisualStatus {
    public:
        explicit GameVisualSink(Impl& impl) : impl_(impl) {
        }
        Core::RuntimeResult Query(const GameVisualQuery& query,
                                  GameVisualObservation& out) override {
            return impl_.QueryVisual(query, out);
        }

    private:
        Impl& impl_;
    };
    class GameMeshSelectionSink final : public IGameMeshSelectionAccess {
    public:
        explicit GameMeshSelectionSink(Impl& impl) : impl_(impl) {
        }
        Core::RuntimeResult ReserveSelection(const GameMeshSelectionRequest& req,
                                             RenderCore::RenderSelectionId& outSel,
                                             GameMeshSelectionTicket& outTicket) override {
            return impl_.ReserveSelection(req, outSel, outTicket);
        }
        Core::RuntimeResult CommitSelection(GameMeshSelectionTicket ticket) override {
            return impl_.CommitSelection(ticket);
        }
        Core::RuntimeResult CancelSelection(GameMeshSelectionTicket ticket) override {
            return impl_.CancelSelection(ticket);
        }
        Core::RuntimeResult ReleaseSelection(Asset::AssetScope scope,
                                             RenderCore::RenderSelectionId id) override {
            return impl_.ReleaseSelection(scope, id);
        }
        Core::RuntimeResult ReacquireSelection(Asset::AssetScope scope,
                                               RenderCore::RenderSelectionId id,
                                               GameMeshSelectionTicket& outTicket) override {
            return impl_.ReacquireSelection(scope, id, outTicket);
        }
        Core::RuntimeResult QuerySelection(const GameVisualQuery& query,
                                           GameVisualObservation& out) const override {
            return impl_.QuerySelection(query, out);
        }

    private:
        Impl& impl_;
    };

    void SetOwner(EngineRuntime* owner) noexcept {
        owner_ = owner;
    }
    void SetSource(IGameInstanceSource& source) noexcept {
        source_ = &source;
    }

private:
    [[nodiscard]] EngineRuntime* Owner() const noexcept {
        return owner_;
    }
    Core::RuntimeResult QueryVisual(const GameVisualQuery& query, GameVisualObservation& output) {
        if (visualThread_ != std::this_thread::get_id())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation,
                                                "Game.VisualQuery", "Owner thread required.");
        const auto* world = worldContext_.PopulationWorld();
        if (worldContext_.HasRetainedWorld())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                "Game.VisualQuery", "World is closing.");
        const auto scope = query.sceneScope;
        if (!world || query.sessionGeneration != sessionGeneration_ || query.world != world->Id() ||
            query.worldGeneration != world->Generation() || !query.sceneScope.IsValid() ||
            !worldContext_.OwnsContentScope(scope) || !assets_->Access(scope).IsOpen() ||
            !query.mesh.IsValid() || !query.material.IsValid())
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidArgument, "Game.VisualQuery",
                "Query does not match the current population scope.");
        GameVisualObservation observed;
        observed.sessionGeneration = sessionGeneration_;
        observed.world = query.world;
        observed.worldGeneration = query.worldGeneration;
        observed.sceneScope = scope;
        observed.deviceEpoch = backend_.Device().DeviceEpoch();
        if (surfaceState_ == SurfaceState::Loaded && sceneRendererLoaded_) {
            RenderCore::RenderContentObservation lower;
            auto result = sceneRenderer_.QueryContent({scope, {query.mesh, query.material}}, lower);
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
    Core::RuntimeResult ReserveSelection(const GameMeshSelectionRequest& req,
                                         RenderCore::RenderSelectionId& outSel,
                                         GameMeshSelectionTicket& outTicket) {
        if (visualThread_ != std::this_thread::get_id())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation,
                                                "Engine.Selection.Reserve",
                                                "Owner thread required.");
        if (!graphicsInitialized_ || !assets_ || sessionState_ == SessionState::Terminated ||
            sessionState_ == SessionState::ShuttingDown || shutdownBeginReady_ ||
            worldContext_.HasRetainedWorld())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                "Engine.Selection.Reserve", "Session unavailable.");
        const auto cap = backend_.Resources().Capabilities();
        if (!cap.indexedDraws || !cap.texturesRGBA8 || !cap.samplers || !cap.materialTemplates ||
            !cap.trackedUploads)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                                "Engine.Selection.Reserve",
                                                "Graphics capabilities unsupported.");
        if (backend_.Device().DeviceEpoch() == 0)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                "Engine.Selection.Reserve",
                                                "Graphics device unavailable.");
        if (!req.scope.IsValid() || !worldContext_.OwnsContentScope(req.scope))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "Engine.Selection.Reserve",
                                                "Invalid or unowned content scope.");
        if (!assets_->Access(req.scope).IsOpen())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                "Engine.Selection.Reserve",
                                                "Content scope is closed.");
        PurgeClosedSelectionTickets();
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
        auto r = sceneRenderer_.ReserveSelection(spec, req.scope, tempSel, gpuTicket);
        if (!r)
            return r;
        if (nextSelectionTicketGen_ == 0)
            nextSelectionTicketGen_ = 1;
        selectionTickets_[slot] = {true, nextSelectionTicketGen_++, req.scope, gpuTicket};
        outSel = tempSel;
        outTicket = {reinterpret_cast<std::uintptr_t>(this), slot,
                     selectionTickets_[slot].generation};
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult CommitSelection(GameMeshSelectionTicket ticket) {
        if (visualThread_ != std::this_thread::get_id())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation,
                                                "Engine.Selection.Commit",
                                                "Owner thread required.");
        if (!graphicsInitialized_ || !assets_ || sessionState_ == SessionState::Terminated ||
            sessionState_ == SessionState::ShuttingDown || shutdownBeginReady_ ||
            worldContext_.HasRetainedWorld())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                "Engine.Selection.Commit",
                                                "Session or World closing.");
        if (!ticket.IsValid() || ticket.domain != reinterpret_cast<std::uintptr_t>(this) ||
            ticket.slot >= selectionTickets_.size())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "Engine.Selection.Commit",
                                                "Invalid selection ticket.");
        auto& entry = selectionTickets_[ticket.slot];
        if (!entry.active || entry.generation != ticket.generation)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound,
                                                "Engine.Selection.Commit",
                                                "Selection ticket not found.");
        const auto scope = entry.scope;
        const auto gpu = entry.gpu;
        entry = {};
        if (!worldContext_.OwnsContentScope(scope) || !assets_->Access(scope).IsOpen()) {
            (void)sceneRenderer_.CancelSelection(gpu);
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                "Engine.Selection.Commit",
                                                "Selection scope closed.");
        }
        return sceneRenderer_.CommitSelection(gpu);
    }
    Core::RuntimeResult CancelSelection(GameMeshSelectionTicket ticket) {
        if (visualThread_ != std::this_thread::get_id())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation,
                                                "Engine.Selection.Cancel",
                                                "Owner thread required.");
        if (!graphicsInitialized_ || !assets_ || sessionState_ == SessionState::Terminated)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                "Engine.Selection.Cancel", "Session unavailable.");
        if (!ticket.IsValid() || ticket.domain != reinterpret_cast<std::uintptr_t>(this) ||
            ticket.slot >= selectionTickets_.size())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "Engine.Selection.Cancel",
                                                "Invalid selection ticket.");
        auto& entry = selectionTickets_[ticket.slot];
        if (!entry.active || entry.generation != ticket.generation)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound,
                                                "Engine.Selection.Cancel",
                                                "Selection ticket not found.");
        const auto gpu = entry.gpu;
        entry = {};
        return sceneRenderer_.CancelSelection(gpu);
    }
    Core::RuntimeResult ReleaseSelection(Asset::AssetScope scope,
                                         RenderCore::RenderSelectionId id) {
        if (visualThread_ != std::this_thread::get_id())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation,
                                                "Engine.Selection.Release",
                                                "Owner thread required.");
        if (!graphicsInitialized_ || !assets_ || sessionState_ == SessionState::Terminated)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                "Engine.Selection.Release", "Session unavailable.");
        if (!id.IsValid() || !scope.IsValid())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "Engine.Selection.Release",
                                                "Invalid selection or scope.");
        if (!worldContext_.OwnsContentScope(scope))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                "Engine.Selection.Release",
                                                "Unowned content scope.");
        return sceneRenderer_.ReleaseSelection(id, scope);
    }
    Core::RuntimeResult ReacquireSelection(Asset::AssetScope scope,
                                           RenderCore::RenderSelectionId id,
                                           GameMeshSelectionTicket& outTicket) {
        if (visualThread_ != std::this_thread::get_id())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation,
                                                "Engine.Selection.Reacquire",
                                                "Owner thread required.");
        if (!graphicsInitialized_ || !assets_ || sessionState_ == SessionState::Terminated ||
            sessionState_ == SessionState::ShuttingDown || shutdownBeginReady_ ||
            worldContext_.HasRetainedWorld() || backend_.Device().DeviceEpoch() == 0)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                "Engine.Selection.Reacquire",
                                                "Session or device unavailable.");
        if (!id.IsValid() || !scope.IsValid() || !worldContext_.OwnsContentScope(scope))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "Engine.Selection.Reacquire",
                                                "Invalid selection or scope.");
        if (!assets_->Access(scope).IsOpen())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                "Engine.Selection.Reacquire",
                                                "Content scope is closed.");
        PurgeClosedSelectionTickets();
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
        auto r = sceneRenderer_.ReacquireSelection(id, scope, gpuTicket);
        if (!r)
            return r;
        if (nextSelectionTicketGen_ == 0)
            nextSelectionTicketGen_ = 1;
        selectionTickets_[slot] = {true, nextSelectionTicketGen_++, scope, gpuTicket};
        outTicket = {reinterpret_cast<std::uintptr_t>(this), slot,
                     selectionTickets_[slot].generation};
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult QuerySelection(const GameVisualQuery& query,
                                       GameVisualObservation& output) const {
        if (visualThread_ != std::this_thread::get_id())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::ThreadViolation,
                                                "Engine.Selection.Query", "Owner thread required.");
        const auto* world = worldContext_.PopulationWorld();
        if (worldContext_.HasRetainedWorld())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                "Engine.Selection.Query", "World is closing.");
        const auto scope = query.sceneScope;
        if (!world || query.sessionGeneration != sessionGeneration_ || query.world != world->Id() ||
            query.worldGeneration != world->Generation() || !scope.IsValid() ||
            !worldContext_.OwnsContentScope(scope) || !assets_ ||
            !assets_->Access(scope).IsOpen() || !query.selection.IsValid())
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidArgument, "Engine.Selection.Query",
                "Query does not match the current population scope.");
        RenderCore::GpuSelectionInfo info{};
        auto descRes = sceneRenderer_.DescribeSelection(query.selection, scope, info);
        if (!descRes)
            return descRes;
        GameVisualObservation observed;
        observed.sessionGeneration = sessionGeneration_;
        observed.world = query.world;
        observed.worldGeneration = query.worldGeneration;
        observed.sceneScope = scope;
        observed.deviceEpoch = backend_.Device().DeviceEpoch();
        if (info.observation.state == RenderCore::RenderResidencyState::Failed) {
            observed.state = GameVisualState::Failed;
            observed.code = info.observation.code;
            observed.stage = static_cast<std::uint32_t>(info.observation.stage);
            observed.failingSlot = info.observation.failingSlot;
            observed.failingSection = info.observation.failingSection;
            observed.failingMaterial = info.observation.failingMaterial;
        }
        if (surfaceState_ == SurfaceState::Loaded && sceneRendererLoaded_ &&
            observed.deviceEpoch != 0) {
            RenderCore::RenderContentObservation lower{};
            auto result = sceneRenderer_.QueryContent({scope, {{}, {}, query.selection}}, lower);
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
    void PurgeClosedSelectionTickets() noexcept {
        if (!assets_)
            return;
        for (auto& entry : selectionTickets_)
            if (entry.active && (!worldContext_.OwnsContentScope(entry.scope) ||
                                 !assets_->Access(entry.scope).IsOpen())) {
                (void)sceneRenderer_.CancelSelection(entry.gpu);
                entry = {};
            }
    }

    void RememberCleanupFailure(const Core::RuntimeResult& failure) {
        if (failure)
            return;
        Record(failure.Stage().c_str(), Core::DiagnosticOutcome::Failure,
               failure.Message().c_str());
        if (shutdownFailure_)
            shutdownFailure_ =
                Core::RuntimeResult::Failure(failure.Code(), failure.Stage().substr(0, 48),
                                             failure.Message().substr(0, 192), failure.Severity());
    }

    GameCleanupResult ShutdownGameChecked() {
        try {
            return gameInstance_->OnShutdownChecked();
        } catch (...) {
            return {
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Game.Shutdown",
                                             "Checked shutdown threw; release safety is unknown."),
                false};
        }
    }

    Core::RuntimeResult ValidateThread(const char* stage) const {
#if JETENGINE_ENABLE_THREAD_VALIDATION
        if (std::this_thread::get_id() != ownerThread_) {
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::ThreadViolation, stage ? stage : "Unknown",
                "Lifecycle callback must execute on the application main thread.");
        }
#else
        (void)stage;
#endif
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult ValidateOperation(LifecycleOperation operation, const char* stage) const {
        if (auto result = ValidateThread(stage); !result) {
            return result;
        }
        if (!IsTransitionAllowed(operation, sessionState_, surfaceState_)) {
            return Invalid(stage, LifecycleOperationName(operation));
        }
        return Core::RuntimeResult::Success();
    }

    static Core::RuntimeResult Invalid(const char* stage, const char* expected) {
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::InvalidTransition, stage ? stage : "Unknown",
            std::string("Invalid lifecycle transition; expected ") + expected + '.');
    }

    bool ConsumeFailure(RuntimeFailureStage stage) noexcept {
#if JETENGINE_ENABLE_AUTOMATION
        if (failureConsumed_ || failureInjection_.Stage() != stage) {
            return false;
        }
        failureConsumed_ = true;
        return true;
#else
        (void)stage;
        return false;
#endif
    }

    Core::RuntimeResult CleanupFailure(const Core::RuntimeResult& failure) {
        Record(failure.Stage().c_str(), Core::DiagnosticOutcome::Failure,
               failure.Message().c_str());
        (void)FinalizeShutdown();
        return failure;
    }

    // Startup failure ownership (FR-025): releases only the stages that
    // reported success, in reverse order, and leaves the session at
    // Constructed rather than finalizing itself -- the host is the only
    // caller of FinalizeShutdown. Constructed means Initialize can be
    // retried. Mirrors CleanupFailure's teardown ordering without the
    // ShuttingDown/Terminated transition or a surface-unload step (no
    // surface can be loaded yet during Initialize).
    Core::RuntimeResult RollbackFailedInitialize(const Core::RuntimeResult& failure) {
        Record(failure.Stage().c_str(), Core::DiagnosticOutcome::Failure,
               failure.Message().c_str());
        publicationAllowed_ = false;
        if (assets_)
            (void)assets_->BeginShutdown();
        if (gameInitialized_ && gameInstance_) {
            // The world close is a no-op if the startup World never opened --
            // but the flush inside is not. A transition that failed while
            // populating has already given the game OnWorldClosing, and what it
            // recorded there has no later frame to be applied in.
            if (worldContext_.HasRetainedWorld()) {
                sessionState_ = SessionState::ShuttingDown;
                RememberCleanupFailure(failure);
                RememberCleanupFailure(worldContext_.LastCleanupFailure());
                return failure;
            }
            auto closed = CloseWorldOutsideTheFrame(WorldCloseReason::StartupFailed);
            if (!closed.releaseReady) {
                sessionState_ = SessionState::ShuttingDown;
                RememberCleanupFailure(failure);
                RememberCleanupFailure(worldContext_.LastCleanupFailure());
                return failure;
            }
            if (!closed.result)
                Record(closed.result.Stage().c_str(), Core::DiagnosticOutcome::Failure,
                       closed.result.Message().c_str());
            Record("Game.Shutdown");
            auto closeScope = objectTable_.Control().OpenCloseScope();
            auto shutdown = ShutdownGameChecked();
            if (!shutdown.releaseReady) {
                sessionState_ = SessionState::ShuttingDown;
                RememberCleanupFailure(failure);
                RememberCleanupFailure(shutdown.result);
                return failure;
            }
            if (!shutdown.result)
                Record(shutdown.result.Stage().c_str(), Core::DiagnosticOutcome::Failure,
                       shutdown.result.Message().c_str());
        }
        {
            auto cleanupScope = objectTable_.Control().OpenApplyScope();
            gameInstance_.reset();
            objectTable_.Control().DestroyAll();
            objectTable_.Control().CloseRegistrations();
        }
        gameInitialized_ = false;
        if (!sceneRenderer_.Shutdown()) {
            sessionState_ = SessionState::ShuttingDown;
            RememberCleanupFailure(failure);
            RememberCleanupFailure(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidTransition, "Renderer.Drain",
                "Held content pins or incomplete fences block shutdown.",
                Core::RuntimeResultSeverity::Recoverable));
            return failure;
        }
        sceneRendererLoaded_ = false;
        selectionTickets_ = {};
        if (assets_) {
            auto drained = assets_->Shutdown();
            if (!drained)
                return drained;
            worldContext_.SetAssetService(nullptr);
            assets_.reset();
            sessionAssets_ = {};
        }
        sceneRenderer_.SetAssetService(nullptr);
        if (graphicsInitialized_) {
            Record("EngineServices.Finalize");
            backend_.Device().Shutdown();
            graphicsInitialized_ = false;
        }
        sessionState_ = SessionState::Constructed;
        gameShutdownReady_ = false;
        shutdownFailure_ = Core::RuntimeResult::Success();
        return failure;
    }

    // Closing a World from outside the frame loop: BeginShutdown, and the
    // startup-failure rollback. Both do to a World exactly what
    // FramePhase::WorldTransition does to it -- end play, notify closing,
    // destroy -- so both owe the game the same two things that phase owes it.
    //
    // **The safe point.** ADR-0011 makes DestroyImmediate legal only inside one,
    // and names the world-closing path as its one anticipated caller. That
    // caller is IGameInstance::OnWorldClosing, which is reached from here as
    // well as from the transition. Without the scope the same call succeeds
    // during a world switch and returns false at shutdown, leaving objects the
    // game meant to release ahead of the World alive past it -- a difference
    // with no reason behind it, on a path the game cannot distinguish. The
    // property is not merely asserted here: nothing is traversing object or
    // entity storage, because no frame phase is executing at all.
    //
    // **The flush.** Destroy is a request, and the only place requests are
    // applied is FlushPendingDestroy. Inside a frame that runs during
    // DeferredRelease; after shutdown no frame follows, so a request the game
    // records in OnWorldClosing would never be applied and every ordinary
    // shutdown would reach ~ObjectTable with a live count above zero. Nothing
    // is lost in memory terms -- teardown destroys what it still holds -- but
    // the live count is the guard that cutting the collector makes necessary,
    // and a guard that trips on every clean run reports nothing.
    //
    // The two are both needed and neither substitutes for the other: the scope
    // does not apply a deferred request, and the flush does not make an
    // immediate destruction legal.
    //
    // The object flush runs *after* the close rather than before it, which is
    // the same order a world switch produces: there, OnWorldClosing records the
    // requests during WorldTransition and DeferredRelease applies them later in
    // that frame, by which point the old World is already gone. An object's
    // destructor must not reach into the World it was associated with in either
    // case, and this path introduces no new obligation.
    GameCleanupResult
    CloseWorldOutsideTheFrame(WorldCloseReason reason = WorldCloseReason::SessionEnded) {
        auto closed =
            worldContext_.CloseCurrentWorld(*gameInstance_, objectTable_.Control(), reason);
        if (closed.releaseReady)
            (void)objectTable_.Control().FlushPendingDestroy();
        return closed;
    }

    // The single source of truth for "what phase is actually executing right
    // now". Record() reads this rather than accepting a phase literal at the
    // call site, so a diagnostic event's phase can never drift from where it
    // was actually recorded. Empty (nullopt) outside the Tick/RenderFrame
    // frame-phase sequence (e.g. during Initialize or shutdown).
    void EnterPhase(FramePhase phase) noexcept {
        currentPhase_ = phase;
        diagnostics_.SetFrame(frameIndex_);
    }
    void ClearPhase() noexcept {
        currentPhase_.reset();
    }

    void Record(const char* stage,
                Core::DiagnosticOutcome outcome = Core::DiagnosticOutcome::Success,
                const char* message = nullptr, bool critical = false) {
        diagnostics_.Record(stage, outcome, sessionGeneration_, surfaceGeneration_, message,
                            currentPhase_ ? FramePhaseName(*currentPhase_) : "",
                            worldContext_.Generation(), false,
                            critical ? Core::DiagnosticRetentionClass::Critical
                                     : Core::DiagnosticRetentionClass::Automatic);
    }

    Core::RuntimeResult PrepareAssets() {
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
        // Tight pool admission falls back to private owner-thread preparation;
        // it never bypasses memory caps or creates an unbounded hidden queue.
        return !admission ? assets_->Pump(false) : Core::RuntimeResult::Success();
    }
    void PrepareWorld() {
        auto* world = worldContext_.CurrentWorld();
        if (!world)
            return;
        World::World::SettlementWork captured;
        if (!world->CaptureSettlement(captured)) {
            worldContext_.SettleCurrentWorldTransforms();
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
        // Never carry an outstanding capture into managed topology callbacks.
        try {
            preparationExecutor_.Fence();
        } catch (...) {
            World::World::Prepare(captured);
        }
        if (!world->ApplySettlement(captured))
            worldContext_.SettleCurrentWorldTransforms();
    }
    RenderBackend::IRenderBackend& backend_;
    GameInstanceFactory factory_ = nullptr;
    IGameInstanceSource* source_ = nullptr; // application borrow; outlives Impl
    Core::RuntimeResult shutdownFailure_ = Core::RuntimeResult::Success();
    bool gameShutdownReady_ = false;
    bool shutdownBeginReady_ = false;
    bool publicationAllowed_ = false;
    // Declared before the play session and before the World slot, so teardown
    // destroys them in the reverse order: the World and its entities first,
    // then the play session, and the table and registry last.
    //
    // **The table goes last because it is the service and they are its users.**
    // A World or a play session being destroyed may still call into the table
    // -- to unregister, to request a destruction, to resolve an identity and be
    // told null. Declaring the table after them would destroy it first and turn
    // every one of those calls into a use-after-free. The same reason will bind
    // harder at ADR-0011 stage 3, when `World` becomes a registered object and
    // its destruction must reach a table that still exists.
    //
    // **What that order costs, stated plainly, because it is not free.** Object
    // destructors run when the World is already gone. That is sound only
    // because an object holds *identities* -- an `ObjectId` or an `EntityId` --
    // and never a `World&` or a pointer into entity storage; a stale identity
    // resolves to nothing, which is an answer, while a stored reference would
    // be a dangling read. An object that keeps a `World&` is a defect this
    // order makes fatal rather than one it protects against, and the same
    // constraint already applies inside a frame: a world switch destroys the
    // old World during WorldTransition and flushes objects later in that same
    // frame (research R1, ADR-0011).
    ObjectRuntime::ObjectTable objectTable_;
    ObjectRuntime::ClassRegistry classRegistry_;
    std::unique_ptr<Asset::ProjectContentLoader> contentLoader_;
    Asset::IAssetByteSource* byteSource_ = nullptr;
    Asset::ProjectContentLimits contentLimits_{};
    std::unique_ptr<Asset::AssetSessionService> assets_;
    Asset::AssetScope sessionAssets_{};
    const Asset::ProjectContentDesc* startupContent_ = nullptr;
    GameInstancePtr gameInstance_;
    WorldContext worldContext_;
    Renderer::SceneRenderer sceneRenderer_;
    // The session's single snapshot buffer, refilled every frame; valid from
    // the start of Extract to the end of Render in the same frame.
    RenderCore::RenderScene renderScene_;
    Private::FramePacketPool framePackets_;
    std::uint32_t preparationWorkers_ = 0;
    Private::BoundedWorkExecutor preparationExecutor_;
    RenderBackend::RenderSurfaceDesc surface_{};
    // The frame's committed input, assigned by value during
    // FramePhase::Input and lent to every reader in that frame.
    // Default-constructed, so a session that has never ticked reports a
    // defined sample rather than uninitialized memory (contract C12).
    Application::InputSnapshot committedInput_{};
    IGameDiagnosticSink* diagnosticObserver_ = nullptr;
    RuntimeSessionGeneration sessionGeneration_ = 0;
    std::uint64_t surfaceGeneration_ = 0;
    std::uint64_t tickIndex_ = 0;
    std::uint64_t frameIndex_ = 0;
    SessionState sessionState_ = SessionState::Constructed;
    SurfaceState surfaceState_ = SurfaceState::None;
    RuntimeFailureInjection failureInjection_{};
    GameDiagnosticSink gameDiagnosticSink_{*this};
    GameVisualSink gameVisualSink_{*this};
    GameMeshSelectionSink gameMeshSelectionSink_{*this};
    struct SelectionTicketSlot final {
        bool active = false;
        std::uint32_t generation = 0;
        Asset::AssetScope scope{};
        RenderCore::GpuSelectionTicket gpu{};
    };
    std::array<SelectionTicketSlot, 64> selectionTickets_{};
    std::uint32_t nextSelectionTicketGen_ = 1;
    const std::thread::id visualThread_ = std::this_thread::get_id();
    EngineRuntime* owner_ = nullptr;
#if JETENGINE_ENABLE_THREAD_VALIDATION
    std::thread::id ownerThread_ = std::this_thread::get_id();
#endif
    Core::DiagnosticRecorder diagnostics_;
    std::optional<FramePhase> currentPhase_;
    double timeDilation_ = 1.0;
    bool graphicsInitialized_ = false;
    bool gameInitialized_ = false;
    bool deferred_ = false;
    StartupStatus startup_{};
    ContentOpeningRequest startupRequest_{};
    std::optional<ContentOpeningRequest> worldDesired_, candidateWorld_;
    Asset::AssetScope worldPrepareScope_{};
    bool worldPreparationRetained_ = false;
    bool worldFinishCommitted_ = false;
    std::uint32_t lastHeldUnclaimed_ = 0, lastFencedUnclaimed_ = 0;
    bool resourceProbe_ = false, componentProbe_ = false, meshModelProbe_ = false;
    std::uint64_t nextProbeContext_ = 1;
    std::array<Private::FramePacketPool::Lease, 2> heldPackets_{};
    std::uint64_t candidateWorldCommit_ = 0;
    bool failureConsumed_ = false;
    bool graphicsIdleForShutdown_ = false;
    bool paused_ = false;
    bool sceneRendererLoaded_ = false;
};

EngineRuntime::EngineRuntime(RenderBackend::IRenderBackend& renderBackend,
                             GameInstanceFactory gameFactory,
                             RuntimeSessionGeneration sessionGeneration,
                             RuntimeFailureInjection failureInjection,
                             Asset::IAssetByteSource* bytes,
                             const Asset::ProjectContentDesc* content,
                             Asset::ProjectContentLimits contentLimits,
                             IGameDiagnosticSink* observer, std::uint32_t preparationWorkers)
    : impl_(std::make_unique<Impl>(renderBackend, gameFactory, sessionGeneration, failureInjection,
                                   bytes, content, contentLimits, observer, preparationWorkers)) {
    impl_->SetOwner(this);
}

EngineRuntime::EngineRuntime(RenderBackend::IRenderBackend& renderBackend,
                             IGameInstanceSource& source, RuntimeSessionGeneration generation,
                             RuntimeFailureInjection injection, Asset::IAssetByteSource* bytes,
                             const Asset::ProjectContentDesc* content,
                             Asset::ProjectContentLimits limits, IGameDiagnosticSink* observer,
                             std::uint32_t workers)
    : EngineRuntime(renderBackend, GameInstanceFactory{}, generation, injection, bytes, content,
                    limits, observer, workers) {
    impl_->SetSource(source);
}

EngineRuntime::~EngineRuntime() {
    if (impl_) {
        (void)impl_->FinalizeShutdown();
        // Destruction cannot report a retryable wait failure. Fail closed
        // instead of freeing possibly in-flight allocations in member teardown.
        if (impl_->Session() != SessionState::Terminated) {
            std::terminate();
        }
    }
}

Core::RuntimeResult EngineRuntime::Initialize(const Application::ApplicationLaunchDesc& launch) {
    return impl_->Initialize(launch);
}

Core::RuntimeResult EngineRuntime::LoadRenderSurface(Application::ReloadReason reason,
                                                     RenderBackend::RenderSurfaceDesc surface) {
    return impl_->LoadRenderSurface(reason, std::move(surface));
}

Core::RuntimeResult EngineRuntime::Tick(double realDeltaSeconds,
                                        const Application::InputSnapshot& input) {
    return impl_->Tick(realDeltaSeconds, input);
}

Core::RuntimeResult EngineRuntime::RenderFrame() {
    return impl_->RenderFrame();
}
Core::RuntimeResult EngineRuntime::BeginShutdown() {
    return impl_->BeginShutdown();
}

Core::RuntimeResult EngineRuntime::UnloadRenderSurface(Application::ReloadReason reason) {
    return impl_->UnloadRenderSurface(reason);
}

Core::RuntimeResult EngineRuntime::FinalizeShutdown() {
    return impl_->FinalizeShutdown();
}
std::size_t EngineRuntime::LastExtractedItemCount() const noexcept {
    return impl_->LastExtractedItemCount();
}
std::size_t EngineRuntime::LastRenderedItemCount() const noexcept {
    return impl_->LastRenderedItemCount();
}
Asset::AssetServiceStats EngineRuntime::AssetStats() const noexcept {
    return impl_->AssetStats();
}
std::size_t EngineRuntime::RenderContentMetadataBytes() const noexcept {
    return impl_->RenderContentMetadataBytes();
}

Core::RuntimeResult EngineRuntime::RequestOpenWorld(World::WorldDesc desc) {
    return impl_->RequestOpenWorld(std::move(desc));
}
Core::RuntimeResult EngineRuntime::RequestOpenWorld(Asset::AssetId id, LevelRequestReceipt& out) {
    return impl_->RequestOpenWorld(id, out);
}
Core::RuntimeResult EngineRuntime::RequestOpenLevel(Asset::AssetId id, LevelRequestReceipt& out) {
    return impl_->RequestOpenLevel(id, out);
}
Core::RuntimeResult EngineRuntime::RequestStreamLevel(Asset::AssetId asset, LevelTarget target,
                                                      LevelRequestReceipt& out) {
    return impl_->RequestStreamLevel(asset, target, out);
}
Core::RuntimeResult EngineRuntime::StreamLevelStatus(Asset::AssetId asset,
                                                     LevelOperationStatus& out) const {
    return impl_->StreamLevelStatus(asset, out);
}
Core::RuntimeResult EngineRuntime::LevelDescriptor(std::uint32_t slot, InitialLevelDesc& out,
                                                   std::uint64_t& rank) const {
    return impl_->LevelDescriptor(slot, out, rank);
}
Core::RuntimeResult EngineRuntime::RetryContentCleanup() {
    return impl_->RetryContentCleanup();
}
ContentResourceStatistics EngineRuntime::ContentResources() const noexcept {
    return impl_->ContentResources();
}
Core::RuntimeResult EngineRuntime::ContentRetention(GameContentRetentionObservation& out) const {
    return impl_->ContentRetention(out);
}
Core::RuntimeResult EngineRuntime::DrainContent(std::uint64_t targetSubmission, bool waitIdle) {
    return impl_->DrainContent(targetSubmission, waitIdle);
}
Core::RuntimeResult EngineRuntime::TrimContentCache() {
    return impl_->TrimContentCache();
}

StartupStatus EngineRuntime::GetStartupStatus() const noexcept {
    return impl_->GetStartupStatus();
}
Core::RuntimeResult EngineRuntime::RequestLevel(std::uint32_t slot, LevelTarget target,
                                                LevelRequestReceipt& out) {
    return impl_->RequestLevel(slot, target, out);
}
Core::RuntimeResult EngineRuntime::LevelStatus(std::uint32_t slot,
                                               LevelOperationStatus& out) const {
    return impl_->LevelStatus(slot, out);
}
Core::RuntimeResult EngineRuntime::LevelStatus(ContentOperationId id,
                                               LevelOperationStatus& out) const {
    return impl_->LevelStatus(id, out);
}
World::World* EngineRuntime::CurrentWorld() noexcept {
    return impl_->CurrentWorld();
}

ObjectRuntime::ObjectAccess EngineRuntime::Objects() noexcept {
    return impl_->Objects();
}
ObjectRuntime::ClassRegistry& EngineRuntime::Classes() noexcept {
    return impl_->Classes();
}

const Application::InputSnapshot& EngineRuntime::CurrentInput() const noexcept {
    return impl_->CurrentInput();
}

ObjectRuntime::ObjectAccess SessionObjects(EngineRuntime& engine) noexcept {
    return engine.Objects();
}

ObjectRuntime::ClassRegistry& SessionClasses(EngineRuntime& engine) noexcept {
    return engine.Classes();
}

const Application::InputSnapshot& SessionInput(EngineRuntime& engine) noexcept {
    return engine.CurrentInput();
}

void EngineRuntime::SetPaused(bool paused) noexcept {
    impl_->SetPaused(paused);
}
Core::RuntimeResult EngineRuntime::SetTimeDilation(double dilation) {
    return impl_->SetTimeDilation(dilation);
}

SessionState EngineRuntime::Session() const noexcept {
    return impl_->Session();
}
SurfaceState EngineRuntime::Surface() const noexcept {
    return impl_->Surface();
}
bool EngineRuntime::CanTick() const noexcept {
    return impl_->CanTick();
}
bool EngineRuntime::CanRender() const noexcept {
    return impl_->CanRender();
}

RuntimeSessionGeneration EngineRuntime::SessionGeneration() const noexcept {
    return impl_->SessionGeneration();
}
std::uint64_t EngineRuntime::SurfaceGeneration() const noexcept {
    return impl_->SurfaceGeneration();
}
std::uint64_t EngineRuntime::GameWorldId() const noexcept {
    return impl_->GameWorldId();
}
const Core::DiagnosticRecorder& EngineRuntime::Diagnostics() const noexcept {
    return impl_->Diagnostics();
}

} // namespace JetEngine::EngineRuntime
