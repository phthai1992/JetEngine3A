#include "EngineRuntime.h"

#include "ApplicationLaunchDesc.h"
#include "ClassRegistry.h"
#include "FramePacketPool.h"
#include "FrameTime.h"
#include "InputSnapshot.h"
#include "LifecycleTransitionTable.h"
#include "ObjectTable.h"
#include "RenderScene.h"
#include "RenderSceneBuilder.h"
#include "RuntimeContentCoordinator.h"
#include "RuntimeDiagnostic.h"
#include "RuntimeFramePipeline.h"
#include "RuntimeLevelCoordinator.h"
#include "SceneRenderer.h"
#include "World.h"
#include "WorldContext.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <optional>
#include <string>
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
    explicit Impl(EngineRuntimeConfig config)
        : backend_(config.renderBackend), factory_(config.gameFactory), source_(config.gameSource),
          content_(config.assetBytes, config.startupContent, config.contentLimits,
                   config.sessionGeneration, config.preparationWorkers),
          subsystems_(std::move(config.subsystems)),
          diagnosticObserver_(config.diagnosticObserver),
          sessionGeneration_(config.sessionGeneration),
          failureInjection_(config.failureInjection) {
        Record("Constructed");
    }

    Core::RuntimeResult Initialize(const Application::ApplicationLaunchDesc& launch) {
        if (auto result = ValidateOperation(LifecycleOperation::Initialize, "Initialize"); !result)
            return result;
        Record("Initialize.Begin");
        if (backend_ == nullptr)
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidArgument, "Initialize",
                "Render backend must not be null."));
        if (source_ && source_->ResourceRequirements().planBytes > 4ULL * 1024 * 1024)
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::CapacityExceeded, "Source.Reservation",
                "Source plan reservation exceeds the aggregate cap.",
                Core::RuntimeResultSeverity::Recoverable));
        if (auto r = content_.ValidateStartupInputs(); !r)
            return r;
        if (!objectTable_.IsUsable())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InitializationFailed,
                                                "ObjectRuntime.Domain",
                                                "Registry domain space is exhausted.");
        if (ConsumeFailure(RuntimeFailureStage::Initialize))
            return RollbackFailedInitialize(
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::InjectedFailure, "Initialize",
                                             "Automation injected a failure at Initialize."));
        if (!launch.IsUsable())
            return RollbackFailedInitialize(
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Initialize",
                                             "Application launch descriptor is not usable."));

        Record("EngineServices.Initialize");
        auto result = backend_->Device().Initialize();
        if (!result)
            return RollbackFailedInitialize(result);
        graphicsInitialized_ = true;
        result = content_.InitializeAssets(sessionGeneration_, worldContext_, sceneRenderer_);
        if (!result)
            return RollbackFailedInitialize(result);
        worldContext_.SetSubsystems(subsystems_.get());
        worldContext_.SetOperationDomain(objectTable_.Domain());
        worldContext_.SetDiagnostics(&gameDiagnosticSink_);
        sceneRenderer_.BindBackend(*backend_);
        renderScene_.items.reserve(RenderCore::kMaxItems);

        if (subsystems_) {
            result = subsystems_->InitializeAll(
                SubsystemInitContext{sessionGeneration_, *Owner(), *subsystems_});
            if (!result)
                return RollbackFailedInitialize(result);
        }

        if ((!factory_ && !source_) || (factory_ && source_))
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::GameFailure, "GameInstance.Create",
                "Exactly one game factory or application source is required."));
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
            provisional.reset();
            return RollbackFailedInitialize(result);
        }
        if (!provisional)
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::GameFailure, "GameInstance.Create",
                "The selected game factory returned no instance."));
        gameInstance_ = std::move(provisional);

        levels_.ConfigureDeferredMode(*gameInstance_, source_);
        resourceProbe_ = source_ && source_->BootOptions().resourceProbe;
        componentProbe_ = source_ && source_->BootOptions().componentProbe;
        meshModelProbe_ = source_ && source_->BootOptions().meshModelProbe;
        Record("Game.Init");
        try {
            result = gameInstance_->OnInit(GameInstanceContext{
                sessionGeneration_, *Owner(), content_.ContentLoader(), content_.StartupContent(),
                content_.SessionAccess(), objectTable_.Domain(), &gameDiagnosticSink_,
                &gameVisualSink_, &gameMeshSelectionSink_, subsystems_.get()});
        } catch (...) {
            result = Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Game.Init",
                                                  "Game initialization threw.");
        }
        if (!result)
            return RollbackFailedInitialize(result);
        gameInitialized_ = true;
        sessionState_ = SessionState::Initialized;

        if (levels_.IsDeferred()) {
            result = levels_.InitializeDeferredStartup(*gameInstance_, source_, worldContext_);
            if (!result)
                return RollbackFailedInitialize(result);
            sessionState_ = SessionState::Running;
            publicationAllowed_ = true;
            Record("Initialize.Complete");
            Record("Startup.Preparing");
            return Core::RuntimeResult::Success();
        }
        return OpenEagerStartupWorld();
    }

    Core::RuntimeResult LoadRenderSurface(Application::ReloadReason reason,
                                          RenderBackend::RenderSurfaceDesc surface) {
        if (auto result = ValidateThread("LoadRenderSurface"); !result)
            return result;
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
        auto result = backend_->Device().LoadRenderSurface(surface);
        if (!result)
            return CleanupFailure(result);
        surface_ = surface;
        surfaceGeneration_ = surface.generation;
        surfaceState_ = SurfaceState::Loaded;

        Record("SceneRenderer.SurfaceLoaded");
        result = sceneRendererLoaded_ ? sceneRenderer_.LoadSurface(surface_)
                                      : sceneRenderer_.Initialize(*backend_, surface_);
        if (!result)
            return CleanupFailure(result);
        sceneRendererLoaded_ = true;
        (void)reason;
        Record("LoadRenderSurface.Complete");
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult Tick(double realDeltaSeconds, const Application::InputSnapshot& input) {
        if (auto result = ValidateTickPreconditions(realDeltaSeconds, input); !result)
            return result;
        const double scaledDelta = paused_ ? 0.0 : realDeltaSeconds * timeDilation_;

        EnterPhase(FramePhase::BeginFrame);
        Record("BeginFrame");
        if (auto r = DispatchSubsystems(FramePhase::BeginFrame, nullptr); !r)
            return FailPhase(r);

        EnterPhase(FramePhase::Input);
        committedInput_ = input;
        {
            char inputMessage[48] = {};
            (void)std::snprintf(inputMessage, sizeof(inputMessage), "sampleSequence=%llu",
                                static_cast<unsigned long long>(committedInput_.sampleSequence));
            Record("InputSnapshot", Core::DiagnosticOutcome::Success, inputMessage);
        }
        if (auto r = DispatchSubsystems(FramePhase::Input, nullptr); !r)
            return FailPhase(r);

        EnterPhase(FramePhase::WorldTransition);
        const bool changingWorld = worldContext_.HasPendingRequest();
        if (changingWorld && worldContext_.CurrentWorld())
            Record("World.Close", Core::DiagnosticOutcome::Success, nullptr, true);
        auto transition = levels_.StepWorldTransition(*gameInstance_, worldContext_,
                                                      content_.Assets(), content_.StartupContent(),
                                                      objectTable_, MakeLevelDiagnostics());
        Record("WorldTransition",
               transition ? Core::DiagnosticOutcome::Success : Core::DiagnosticOutcome::Failure,
               transition ? nullptr : transition.Message().c_str());
        if (!transition) {
            publicationAllowed_ = false;
            RememberCleanupFailure(worldContext_.LastCleanupFailure());
            return FailPhase(transition);
        }
        if (changingWorld && worldContext_.CurrentWorld())
            Record("World.Open", Core::DiagnosticOutcome::Success, nullptr, true);
        if (auto r = DispatchSubsystems(FramePhase::WorldTransition, nullptr); !r)
            return FailPhase(r);

        Application::FrameTime time{};
        time.realDeltaSeconds = realDeltaSeconds;
        time.deltaSeconds = scaledDelta;
        time.tickIndex = tickIndex_;
        time.frameIndex = frameIndex_;
        time.paused = paused_;
        EnterPhase(FramePhase::Tick);
        if (auto completed = content_.PrepareAssets(); !completed)
            return FailPhase(completed);
        worldContext_.TickCurrentWorld(time);
        if (const auto* world = worldContext_.CurrentWorld())
            time.worldTimeSeconds = world->TimeSeconds();
        Record("World.Tick");
        if (auto r = DispatchSubsystems(FramePhase::Tick, &time); !r)
            return FailPhase(r);
        auto gameResult = gameInstance_->OnTick(GameUpdateContext{
            time, committedInput_, worldContext_.CurrentWorld(), &gameDiagnosticSink_,
            worldContext_.CurrentWorld() ? worldContext_.Assets() : content_.SessionAccess()});
        Record("Game.Tick",
               gameResult ? Core::DiagnosticOutcome::Success : Core::DiagnosticOutcome::Failure);
        if (!gameResult) {
            publicationAllowed_ = false;
            return FailPhase(gameResult);
        }
        if (sessionState_ != SessionState::Running || worldContext_.HasRetainedWorld() ||
            levels_.HasRetainedPreparation()) {
            publicationAllowed_ = false;
            return FailPhase(Invalid("Tick", "a running session with release-ready ownership"));
        }
        ++tickIndex_;

        EnterPhase(FramePhase::DeferredRelease);
        {
            auto safePoint = objectTable_.Control().OpenApplyScope();
            (void)objectTable_.Control().FlushPendingDestroy();
            Record("ObjectRelease");
            worldContext_.FlushCurrentWorldRelease();
            Record("DeferredRelease");
            content_.PrepareWorld(worldContext_);
            auto released = worldContext_.ReleaseLevels(*gameInstance_);
            if (!released) {
                publicationAllowed_ = false;
                return FailPhase(released);
            }
            sceneRenderer_.CollectContent();
            framePipeline_.EmitResourceProbeIfChanged(resourceProbe_, sceneRenderer_,
                                                      gameDiagnosticSink_);
            Record("World.TransformSettle");
        }
        if (auto r = DispatchSubsystems(FramePhase::DeferredRelease, &time); !r)
            return FailPhase(r);
        ClearPhase();
        publicationAllowed_ = true;
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult RenderFrame() {
        if (auto result = ValidateThread("RenderFrame"); !result)
            return result;
        if (!publicationAllowed_ || worldContext_.HasRetainedWorld() ||
            levels_.HasRetainedPreparation()) {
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

        const auto cb = MakeFrameCallbacks();
        if (auto extract = framePipeline_.RunExtractPhase(worldContext_, *gameInstance_, surface_,
                                                          renderScene_, cb);
            !extract)
            return extract;
        return framePipeline_.RunRenderPresentPhase(
            worldContext_, *backend_, sceneRenderer_, surface_, renderScene_, framePackets_,
            heldPackets_, sessionGeneration_, surfaceGeneration_, frameIndex_, resourceProbe_,
            diagnosticObserver_, cb);
    }

    Core::RuntimeResult BeginShutdown() {
        if (auto result = ValidateThread("BeginShutdown"); !result)
            return result;
        shutdownBeginReady_ = false;
        if (!IsTransitionAllowed(LifecycleOperation::BeginShutdown, sessionState_, surfaceState_))
            return Core::RuntimeResult::Success();
        for (auto& held : heldPackets_)
            held.Reset();
        if (!framePackets_.Drain())
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidTransition, "FramePublication.Drain",
                "A consumer lease remains outstanding.", Core::RuntimeResultSeverity::Recoverable);
        sessionState_ = SessionState::ShuttingDown;
        publicationAllowed_ = false;
        objectTable_.Control().BeginShutdown();
        content_.BeginShutdownAssets();
        Record("BeginShutdown");
        if (auto r = levels_.CancelShutdownPreparations(gameInstance_.get(), worldContext_,
                                                        content_.Assets());
            !r)
            return r;
        if (graphicsInitialized_ && !graphicsIdleForShutdown_) {
            Record("Graphics.WaitIdle");
            auto result = backend_->Device().WaitIdle();
            graphicsIdleForShutdown_ = result.Succeeded();
            if (!result)
                return result;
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
        if (auto result = ValidateThread("UnloadRenderSurface"); !result)
            return result;
        if (surfaceState_ != SurfaceState::Loaded)
            return Core::RuntimeResult::Success();
        if (!IsTransitionAllowed(LifecycleOperation::UnloadRenderSurface, sessionState_,
                                 surfaceState_))
            return Invalid("UnloadRenderSurface", "not Terminated, with a loaded surface");

        const bool shutdown = EndsRuntimeSession(reason);
        Record("UnloadRenderSurface.Begin");
        if (!shutdown || !graphicsIdleForShutdown_) {
            Record("Graphics.WaitIdle");
            auto result = backend_->Device().WaitIdle();
            if (!result)
                return result;
        }
        Record("SceneRenderer.SurfaceUnloading");
        for (auto& held : heldPackets_)
            held.Reset();
        framePackets_.CollectReturned();
        sceneRenderer_.CollectContent();
        if (shutdown && !framePackets_.Drain())
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidTransition, "FramePublication.Drain",
                "A consumer lease remains outstanding.", Core::RuntimeResultSeverity::Recoverable);
        sceneRenderer_.UnloadSurface(surface_.generation);
        Record("GraphicsSurface.Unload");
        backend_->Device().UnloadRenderSurface(surface_.generation);
        surfaceState_ = SurfaceState::None;
        surface_ = {};
        Record("UnloadRenderSurface.Complete");
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult FinalizeShutdown() {
        if (auto result = ValidateThread("FinalizeShutdown"); !result)
            return result;
        if (sessionState_ == SessionState::Terminated)
            return shutdownFailure_;

        Core::RuntimeResult firstFailure = BeginShutdown();
        if (!shutdownBeginReady_)
            return firstFailure;
        if (surfaceState_ == SurfaceState::Loaded) {
            auto unload = UnloadRenderSurface(Application::ReloadReason::Shutdown);
            if (!unload)
                return unload;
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
        if (auto drained = content_.DrainAssets(); !drained)
            return drained;
        gameInstance_.reset();
        gameInitialized_ = false;
        objectTable_.Control().DestroyAll();
        objectTable_.Control().CloseRegistrations();
        if (subsystems_)
            subsystems_->ShutdownAllReverse();
        if (graphicsInitialized_) {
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
            content_.ClearSelectionTickets();
            Record("EngineServices.Finalize");
            if (auto drained = content_.ShutdownAssets(worldContext_, sceneRenderer_); !drained)
                return drained;
            backend_->Device().Shutdown();
            graphicsInitialized_ = false;
        }
        sessionState_ = SessionState::Terminated;
        Record("FinalizeShutdown");
        return shutdownFailure_;
    }

    Core::RuntimeResult RequestOpenWorld(World::WorldDesc desc) {
        if (auto r = ValidateOperation(LifecycleOperation::RequestOpenWorld, "RequestOpenWorld"); !r)
            return r;
        return levels_.RequestOpenWorld(std::move(desc), worldContext_);
    }
    Core::RuntimeResult RequestOpenWorld(Asset::AssetId id, LevelRequestReceipt& out) {
        if (auto r = ValidateThread("World.Request"); !r) return r;
        return levels_.RequestOpenContent(ContentRootKind::WorldDocument, id, out, sessionState_, worldContext_, content_.StartupContent());
    }
    Core::RuntimeResult RequestOpenLevel(Asset::AssetId id, LevelRequestReceipt& out) {
        if (auto r = ValidateThread("World.Request"); !r) return r;
        return levels_.RequestOpenContent(ContentRootKind::LevelDocument, id, out, sessionState_, worldContext_, content_.StartupContent());
    }

    Core::RuntimeResult RetryContentCleanup() {
        if (auto r = ValidateThread("Content.Retry"); !r) return r;
        if (sessionState_ != SessionState::Running) return Invalid("Content.Retry", "a running session");
        for (auto& held : heldPackets_) held.Reset();
        framePackets_.CollectReturned();
        if (auto* assets = content_.Assets()) (void)assets->Pump();
        sceneRenderer_.CollectContent();
        if (worldContext_.HasRetainedWorld()) {
            EnterPhase(FramePhase::WorldTransition);
            auto r = worldContext_.RetryLevels(*gameInstance_, objectTable_.Control());
            ClearPhase();
            if (!r) return r;
            if (worldContext_.HasRetainedWorld()) {
                auto closed = CloseWorldOutsideTheFrame(WorldCloseReason::StartupFailed);
                if (!closed.releaseReady)
                    return closed.result ? Invalid("Content.Retry", "release-ready World") : closed.result;
            }
        }
        if (auto r = levels_.FinishRetainedPreparationOnRetry(*gameInstance_, worldContext_, content_.Assets()); !r)
            return r;
        publicationAllowed_ = true;
        worldContext_.BlockLevelRequests(false);
        return Core::RuntimeResult::Success();
    }

    StartupStatus GetStartupStatus() const noexcept { return levels_.GetStartupStatus(); }
    ContentResourceStatistics ContentResources() const noexcept {
        return content_.ContentResources(gameInstance_.get(), sceneRenderer_, backend_, heldPackets_);
    }
    Core::RuntimeResult ContentRetention(GameContentRetentionObservation& out) const {
        if (auto r = ValidateThread("Content.Retention"); !r) return r;
        return content_.ContentRetention(out, ContentState(), sceneRenderer_, backend_, heldPackets_);
    }
    Core::RuntimeResult DrainContent(std::uint64_t targetSubmission, bool waitIdle) {
        if (auto r = ValidateThread("Content.Drain"); !r) return r;
        return content_.DrainContent(targetSubmission, waitIdle, graphicsInitialized_, framePackets_, heldPackets_, sceneRenderer_, backend_);
    }
    Core::RuntimeResult TrimContentCache() {
        if (auto r = ValidateThread("Content.Trim"); !r) return r;
        return content_.TrimContentCache(framePackets_, heldPackets_, sceneRenderer_);
    }
    Core::RuntimeResult RequestLevel(std::uint32_t slot, LevelTarget target, LevelRequestReceipt& out) {
        if (auto r = ValidateThread("Level.Request"); !r) return r;
        return levels_.RequestLevel(slot, target, out, sessionState_, worldContext_);
    }
    Core::RuntimeResult LevelStatus(std::uint32_t slot, LevelOperationStatus& out) const {
        if (auto r = ValidateThread("Level.Status"); !r) return r;
        return levels_.LevelStatus(slot, out, worldContext_);
    }
    Core::RuntimeResult LevelStatus(ContentOperationId id, LevelOperationStatus& out) const {
        if (auto r = ValidateThread("Level.Status"); !r) return r;
        return levels_.LevelStatus(id, out, worldContext_);
    }
    Core::RuntimeResult RequestStreamLevel(Asset::AssetId asset, LevelTarget target, LevelRequestReceipt& out) {
        if (auto r = ValidateThread("Level.Request"); !r) return r;
        return levels_.RequestStreamLevel(asset, target, out, sessionState_, worldContext_, content_.StartupContent());
    }
    Core::RuntimeResult StreamLevelStatus(Asset::AssetId asset, LevelOperationStatus& out) const {
        if (auto r = ValidateThread("Level.Status"); !r) return r;
        return levels_.StreamLevelStatus(asset, out, worldContext_, content_.StartupContent());
    }
    Core::RuntimeResult LevelDescriptor(std::uint32_t slot, InitialLevelDesc& out, std::uint64_t& rank) const {
        if (auto r = ValidateThread("Level.Descriptor"); !r) return r;
        return levels_.LevelDescriptor(slot, out, rank, worldContext_);
    }

    World::World* CurrentWorld() noexcept { return worldContext_.CurrentWorld(); }
    std::size_t LastExtractedItemCount() const noexcept { return renderScene_.items.size(); }
    std::size_t LastRenderedItemCount() const noexcept {
        return static_cast<std::size_t>(sceneRenderer_.LastContentStats().rendered);
    }
    Asset::AssetServiceStats AssetStats() const noexcept { return content_.AssetStats(); }
    std::size_t RenderContentMetadataBytes() const noexcept { return sceneRenderer_.ContentMetadataBytes(); }
    ObjectRuntime::ObjectAccess Objects() noexcept { return objectTable_.Access(); }
    ObjectRuntime::ClassRegistry& Classes() noexcept { return classRegistry_; }
    const SubsystemRegistry* Subsystems() const noexcept { return subsystems_.get(); }
    void SetPaused(bool paused) noexcept { paused_ = paused; }
    Core::RuntimeResult SetTimeDilation(double dilation) {
        if (auto result = ValidateThread("SetTimeDilation"); !result)
            return result;
        if (!std::isfinite(dilation))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "SetTimeDilation", "Time dilation must be finite.",
                                                Core::RuntimeResultSeverity::Recoverable);
        timeDilation_ = dilation < 0.0 ? 0.0 : dilation;
        return Core::RuntimeResult::Success();
    }
    SessionState Session() const noexcept { return sessionState_; }
    SurfaceState Surface() const noexcept { return surfaceState_; }
    const Application::InputSnapshot& CurrentInput() const noexcept { return committedInput_; }
    bool CanTick() const noexcept {
        return sessionState_ == SessionState::Running && !worldContext_.HasRetainedWorld() &&
               !levels_.HasRetainedPreparation();
    }
    bool CanRender() const noexcept {
        return CanTick() && publicationAllowed_ && surfaceState_ == SurfaceState::Loaded;
    }
    RuntimeSessionGeneration SessionGeneration() const noexcept { return sessionGeneration_; }
    std::uint64_t SurfaceGeneration() const noexcept { return surfaceGeneration_; }
    std::uint64_t GameWorldId() const noexcept {
        const auto* world = worldContext_.CurrentWorld();
        return world ? world->Id().Value() : 0;
    }
    const Core::DiagnosticRecorder& Diagnostics() const noexcept { return diagnostics_; }
    void SetOwner(EngineRuntime* owner) noexcept { owner_ = owner; }

    void RecordGameDiagnostic(const char* stage, const char* message,
                              bool critical = false) noexcept {
        framePipeline_.RecordGameDiagnostic(stage, message, critical, diagnosticObserver_,
                                            componentProbe_, meshModelProbe_, objectTable_.Domain(),
                                            sessionGeneration_, surfaceGeneration_, currentPhase_,
                                            worldContext_.Generation(), diagnostics_,
                                            MakeFrameCallbacks());
    }

private:
    class GameDiagnosticSink final : public IGameDiagnosticSink {
    public:
        explicit GameDiagnosticSink(Impl& impl) noexcept : impl_(impl) {}
        void Record(const char* s, const char* m) noexcept override { impl_.RecordGameDiagnostic(s, m); }
        void RecordCritical(const char* s, const char* m) noexcept override { impl_.RecordGameDiagnostic(s, m, true); }
    private:
        Impl& impl_;
    };
    class GameVisualSink final : public IGameVisualStatus {
    public:
        explicit GameVisualSink(Impl& impl) noexcept : impl_(impl) {}
        Core::RuntimeResult Query(const GameVisualQuery& q, GameVisualObservation& out) override {
            return impl_.content_.QueryVisual(q, out, impl_.ContentState(), impl_.worldContext_, impl_.sceneRenderer_, impl_.backend_);
        }
    private:
        Impl& impl_;
    };
    class GameMeshSelectionSink final : public IGameMeshSelectionAccess {
    public:
        explicit GameMeshSelectionSink(Impl& impl) noexcept : impl_(impl) {}
        Core::RuntimeResult ReserveSelection(const GameMeshSelectionRequest& req, RenderCore::RenderSelectionId& s, GameMeshSelectionTicket& t) override {
            return impl_.content_.ReserveSelection(req, s, t, impl_.ContentState(), impl_.worldContext_, impl_.sceneRenderer_, impl_.backend_);
        }
        Core::RuntimeResult CommitSelection(GameMeshSelectionTicket t) override {
            return impl_.content_.CommitSelection(t, impl_.ContentState(), impl_.worldContext_, impl_.sceneRenderer_);
        }
        Core::RuntimeResult CancelSelection(GameMeshSelectionTicket t) override {
            return impl_.content_.CancelSelection(t, impl_.ContentState(), impl_.sceneRenderer_);
        }
        Core::RuntimeResult ReleaseSelection(Asset::AssetScope sc, RenderCore::RenderSelectionId id) override {
            return impl_.content_.ReleaseSelection(sc, id, impl_.ContentState(), impl_.worldContext_, impl_.sceneRenderer_);
        }
        Core::RuntimeResult ReacquireSelection(Asset::AssetScope sc, RenderCore::RenderSelectionId id, GameMeshSelectionTicket& t) override {
            return impl_.content_.ReacquireSelection(sc, id, t, impl_.ContentState(), impl_.worldContext_, impl_.sceneRenderer_, impl_.backend_);
        }
        Core::RuntimeResult QuerySelection(const GameVisualQuery& q, GameVisualObservation& out) const override {
            return impl_.content_.QuerySelection(q, out, impl_.ContentState(), impl_.worldContext_, impl_.sceneRenderer_, impl_.backend_);
        }
    private:
        Impl& impl_;
    };
    RuntimeContentStateView ContentState() const noexcept {
        return {sessionGeneration_, sessionState_, surfaceState_, graphicsInitialized_, sceneRendererLoaded_, shutdownBeginReady_};
    }
    EngineRuntime* Owner() const noexcept { return owner_; }

    LevelCoordinatorDiagnostics MakeLevelDiagnostics() noexcept {
        return {this,
                [](void* ctx, const char* stage, Core::DiagnosticOutcome outcome,
                   const char* message, bool critical) {
                    static_cast<Impl*>(ctx)->Record(stage, outcome, message, critical);
                },
                [](void* ctx, const Core::RuntimeResult& failure) {
                    static_cast<Impl*>(ctx)->RememberCleanupFailure(failure);
                }};
    }

    Core::RuntimeResult DispatchSubsystems(FramePhase phase, const Application::FrameTime* time) {
        if (!subsystems_)
            return Core::RuntimeResult::Success();
        SubsystemFrameContext ctx{phase, time, &committedInput_, worldContext_.CurrentWorld(),
                                  subsystems_.get()};
        return subsystems_->DispatchPhase(phase, ctx);
    }

    Core::RuntimeResult FailPhase(const Core::RuntimeResult& result) noexcept { ClearPhase(); return result; }

    Core::RuntimeResult OpenEagerStartupWorld() {
        World::WorldDesc startupWorld;
        try {
            startupWorld = gameInstance_->StartupWorld();
        } catch (...) {
            return RollbackFailedInitialize(
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "StartupWorld",
                                             "Startup descriptor callback threw."));
        }
        if (!startupWorld.IsUsable())
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidArgument, "StartupWorld",
                "The startup world descriptor is not usable."));
        auto result = worldContext_.RequestOpenWorld(std::move(startupWorld));
        if (!result)
            return RollbackFailedInitialize(result);
        EnterPhase(FramePhase::WorldTransition);
        Record("WorldTransition.Begin");
        result = worldContext_.ApplyPendingTransition(*gameInstance_, objectTable_.Control());
        ClearPhase();
        if (!result)
            return RollbackFailedInitialize(result);
        if (worldContext_.CurrentWorld())
            Record("World.Open", Core::DiagnosticOutcome::Success, nullptr, true);
        sessionState_ = SessionState::Running;
        publicationAllowed_ = true;
        levels_.MarkEagerReady();
        Record("Initialize.Complete");
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult ValidateTickPreconditions(double realDeltaSeconds,
                                                  const Application::InputSnapshot& input) const {
        if (auto result = ValidateOperation(LifecycleOperation::Tick, "Tick"); !result)
            return result;
        if (worldContext_.HasRetainedWorld() || levels_.HasRetainedPreparation())
            return Invalid("Tick", "release-ready content cleanup");
        if (!std::isfinite(realDeltaSeconds) || realDeltaSeconds < 0.0)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Tick",
                                                "Delta time must be finite and non-negative.");
        const double scaledDelta = paused_ ? 0.0 : realDeltaSeconds * timeDilation_;
        if (!std::isfinite(scaledDelta))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Tick",
                                                "Scaled delta time must be finite.",
                                                Core::RuntimeResultSeverity::Recoverable);
        if (input.events.count > Application::kInputEventCapacity ||
            input.contactCount > Application::kInputContactCapacity)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Input",
                                                "Input counts exceed fixed storage.",
                                                Core::RuntimeResultSeverity::Recoverable);
        if (committedInput_.inputEpoch && input.inputEpoch < committedInput_.inputEpoch)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition, "Input",
                                                "Input epoch predates the committed epoch.",
                                                Core::RuntimeResultSeverity::Recoverable);
        return Core::RuntimeResult::Success();
    }

    FramePipelineCallbacks MakeFrameCallbacks() noexcept {
        return {this,
                [](void* ctx, FramePhase p) noexcept { static_cast<Impl*>(ctx)->EnterPhase(p); },
                [](void* ctx) noexcept { static_cast<Impl*>(ctx)->ClearPhase(); },
                [](void* ctx, const char* s, Core::DiagnosticOutcome o, const char* m, bool c) {
                    static_cast<Impl*>(ctx)->Record(s, o, m, c);
                },
                [](void* ctx, FramePhase p) {
                    return static_cast<Impl*>(ctx)->DispatchSubsystems(p, nullptr);
                }};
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
            return gameInstance_->OnShutdown();
        } catch (...) {
            return {
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Game.Shutdown",
                                             "Checked shutdown threw; release safety is unknown."),
                false};
        }
    }

    Core::RuntimeResult ValidateThread(const char* stage) const {
#if JETENGINE_ENABLE_THREAD_VALIDATION
        if (std::this_thread::get_id() != ownerThread_)
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::ThreadViolation, stage ? stage : "Unknown",
                "Lifecycle callback must execute on the application main thread.");
#else
        (void)stage;
#endif
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult ValidateOperation(LifecycleOperation operation, const char* stage) const {
        if (auto result = ValidateThread(stage); !result)
            return result;
        if (!IsTransitionAllowed(operation, sessionState_, surfaceState_))
            return Invalid(stage, LifecycleOperationName(operation));
        return Core::RuntimeResult::Success();
    }

    static Core::RuntimeResult Invalid(const char* stage, const char* expected) {
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::InvalidTransition, stage ? stage : "Unknown",
            std::string("Invalid lifecycle transition; expected ") + expected + '.');
    }

    bool ConsumeFailure(RuntimeFailureStage stage) noexcept {
#if JETENGINE_ENABLE_AUTOMATION
        if (failureConsumed_ || failureInjection_.Stage() != stage)
            return false;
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

    Core::RuntimeResult RollbackFailedInitialize(const Core::RuntimeResult& failure) {
        Record(failure.Stage().c_str(), Core::DiagnosticOutcome::Failure,
               failure.Message().c_str());
        publicationAllowed_ = false;
        content_.BeginShutdownAssets();
        if (gameInitialized_ && gameInstance_) {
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
        if (subsystems_)
            subsystems_->ShutdownAllReverse();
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
        content_.ClearSelectionTickets();
        if (auto drained = content_.ShutdownAssets(worldContext_, sceneRenderer_); !drained)
            return drained;
        if (graphicsInitialized_) {
            Record("EngineServices.Finalize");
            backend_->Device().Shutdown();
            graphicsInitialized_ = false;
        }
        sessionState_ = SessionState::Constructed;
        gameShutdownReady_ = false;
        shutdownFailure_ = Core::RuntimeResult::Success();
        return failure;
    }

    GameCleanupResult
    CloseWorldOutsideTheFrame(WorldCloseReason reason = WorldCloseReason::SessionEnded) {
        auto closed =
            worldContext_.CloseCurrentWorld(*gameInstance_, objectTable_.Control(), reason);
        if (closed.releaseReady)
            (void)objectTable_.Control().FlushPendingDestroy();
        return closed;
    }

    void EnterPhase(FramePhase phase) noexcept { currentPhase_ = phase; diagnostics_.SetFrame(frameIndex_); }
    void ClearPhase() noexcept { currentPhase_.reset(); }
    void Record(const char* stage, Core::DiagnosticOutcome outcome = Core::DiagnosticOutcome::Success,
                const char* message = nullptr, bool critical = false) {
        diagnostics_.Record(stage, outcome, sessionGeneration_, surfaceGeneration_, message,
                            currentPhase_ ? FramePhaseName(*currentPhase_) : "",
                            worldContext_.Generation(), false,
                            critical ? Core::DiagnosticRetentionClass::Critical
                                     : Core::DiagnosticRetentionClass::Automatic);
    }

    RenderBackend::IRenderBackend* backend_ = nullptr;
    GameInstanceFactory factory_ = nullptr;
    IGameInstanceSource* source_ = nullptr;
    Core::RuntimeResult shutdownFailure_ = Core::RuntimeResult::Success();
    bool gameShutdownReady_ = false;
    bool shutdownBeginReady_ = false;
    bool publicationAllowed_ = false;
    // Declared BEFORE Subsystems, GameInstance, WorldContext, and Coordinators
    // so C++ reverse member destruction destroys World/Game before Subsystems,
    // and destroys objectTable_ LAST.
    ObjectRuntime::ObjectTable objectTable_;
    ObjectRuntime::ClassRegistry classRegistry_;
    RuntimeContentCoordinator content_;
    std::unique_ptr<SubsystemRegistry> subsystems_;
    GameInstancePtr gameInstance_;
    WorldContext worldContext_;
    Renderer::SceneRenderer sceneRenderer_;
    RuntimeLevelCoordinator levels_;
    RuntimeFramePipeline framePipeline_;
    RenderCore::RenderScene renderScene_;
    Private::FramePacketPool framePackets_;
    RenderBackend::RenderSurfaceDesc surface_{};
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
    EngineRuntime* owner_ = nullptr;
#if JETENGINE_ENABLE_THREAD_VALIDATION
    std::thread::id ownerThread_ = std::this_thread::get_id();
#endif
    Core::DiagnosticRecorder diagnostics_;
    std::optional<FramePhase> currentPhase_;
    double timeDilation_ = 1.0;
    bool graphicsInitialized_ = false;
    bool gameInitialized_ = false;
    bool resourceProbe_ = false, componentProbe_ = false, meshModelProbe_ = false;
    std::array<Private::FramePacketPool::Lease, 2> heldPackets_{};
    bool failureConsumed_ = false;
    bool graphicsIdleForShutdown_ = false;
    bool paused_ = false;
    bool sceneRendererLoaded_ = false;
};

EngineRuntime::EngineRuntime(EngineRuntimeConfig config)
    : impl_(std::make_unique<Impl>(std::move(config))) {
    impl_->SetOwner(this);
}

EngineRuntime::~EngineRuntime() {
    if (impl_) {
        (void)impl_->FinalizeShutdown();
        if (impl_->Session() != SessionState::Terminated)
            std::terminate();
    }
}

Core::RuntimeResult EngineRuntime::Initialize(const Application::ApplicationLaunchDesc& launch) { return impl_->Initialize(launch); }
Core::RuntimeResult EngineRuntime::LoadRenderSurface(Application::ReloadReason reason, RenderBackend::RenderSurfaceDesc surface) { return impl_->LoadRenderSurface(reason, surface); }
Core::RuntimeResult EngineRuntime::Tick(double realDeltaSeconds, const Application::InputSnapshot& input) { return impl_->Tick(realDeltaSeconds, input); }
Core::RuntimeResult EngineRuntime::RenderFrame() { return impl_->RenderFrame(); }
Core::RuntimeResult EngineRuntime::BeginShutdown() { return impl_->BeginShutdown(); }
Core::RuntimeResult EngineRuntime::UnloadRenderSurface(Application::ReloadReason reason) { return impl_->UnloadRenderSurface(reason); }
Core::RuntimeResult EngineRuntime::FinalizeShutdown() { return impl_->FinalizeShutdown(); }
Core::RuntimeResult EngineRuntime::RequestOpenWorld(World::WorldDesc desc) { return impl_->RequestOpenWorld(std::move(desc)); }
Core::RuntimeResult EngineRuntime::RequestOpenWorld(Asset::AssetId id, LevelRequestReceipt& out) { return impl_->RequestOpenWorld(id, out); }
Core::RuntimeResult EngineRuntime::RequestOpenLevel(Asset::AssetId id, LevelRequestReceipt& out) { return impl_->RequestOpenLevel(id, out); }
Core::RuntimeResult EngineRuntime::RetryContentCleanup() { return impl_->RetryContentCleanup(); }
ContentResourceStatistics EngineRuntime::ContentResources() const noexcept { return impl_->ContentResources(); }
Core::RuntimeResult EngineRuntime::ContentRetention(GameContentRetentionObservation& out) const { return impl_->ContentRetention(out); }
Core::RuntimeResult EngineRuntime::DrainContent(std::uint64_t targetSubmission, bool waitIdle) { return impl_->DrainContent(targetSubmission, waitIdle); }
Core::RuntimeResult EngineRuntime::TrimContentCache() { return impl_->TrimContentCache(); }
Core::RuntimeResult EngineRuntime::RequestLevel(std::uint32_t slot, LevelTarget target, LevelRequestReceipt& out) { return impl_->RequestLevel(slot, target, out); }
Core::RuntimeResult EngineRuntime::LevelStatus(std::uint32_t slot, LevelOperationStatus& out) const { return impl_->LevelStatus(slot, out); }
Core::RuntimeResult EngineRuntime::LevelStatus(ContentOperationId id, LevelOperationStatus& out) const { return impl_->LevelStatus(id, out); }
Core::RuntimeResult EngineRuntime::RequestStreamLevel(Asset::AssetId asset, LevelTarget target, LevelRequestReceipt& out) { return impl_->RequestStreamLevel(asset, target, out); }
Core::RuntimeResult EngineRuntime::StreamLevelStatus(Asset::AssetId asset, LevelOperationStatus& out) const { return impl_->StreamLevelStatus(asset, out); }
Core::RuntimeResult EngineRuntime::LevelDescriptor(std::uint32_t slot, InitialLevelDesc& out, std::uint64_t& rank) const { return impl_->LevelDescriptor(slot, out, rank); }
World::World* EngineRuntime::CurrentWorld() noexcept { return impl_->CurrentWorld(); }
StartupStatus EngineRuntime::GetStartupStatus() const noexcept { return impl_->GetStartupStatus(); }
ObjectRuntime::ObjectAccess EngineRuntime::Objects() noexcept { return impl_->Objects(); }
ObjectRuntime::ClassRegistry& EngineRuntime::Classes() noexcept { return impl_->Classes(); }
const SubsystemRegistry* EngineRuntime::Subsystems() const noexcept { return impl_->Subsystems(); }
ObjectRuntime::ObjectAccess SessionObjects(EngineRuntime& engine) noexcept { return engine.Objects(); }
ObjectRuntime::ClassRegistry& SessionClasses(EngineRuntime& engine) noexcept { return engine.Classes(); }
const Application::InputSnapshot& SessionInput(EngineRuntime& engine) noexcept { return engine.CurrentInput(); }
void EngineRuntime::SetPaused(bool paused) noexcept { impl_->SetPaused(paused); }
Core::RuntimeResult EngineRuntime::SetTimeDilation(double dilation) { return impl_->SetTimeDilation(dilation); }
SessionState EngineRuntime::Session() const noexcept { return impl_->Session(); }
SurfaceState EngineRuntime::Surface() const noexcept { return impl_->Surface(); }
const Application::InputSnapshot& EngineRuntime::CurrentInput() const noexcept { return impl_->CurrentInput(); }
bool EngineRuntime::CanTick() const noexcept { return impl_->CanTick(); }
bool EngineRuntime::CanRender() const noexcept { return impl_->CanRender(); }
RuntimeSessionGeneration EngineRuntime::SessionGeneration() const noexcept { return impl_->SessionGeneration(); }
std::uint64_t EngineRuntime::SurfaceGeneration() const noexcept { return impl_->SurfaceGeneration(); }
std::uint64_t EngineRuntime::GameWorldId() const noexcept { return impl_->GameWorldId(); }
std::size_t EngineRuntime::LastExtractedItemCount() const noexcept { return impl_->LastExtractedItemCount(); }
std::size_t EngineRuntime::LastRenderedItemCount() const noexcept { return impl_->LastRenderedItemCount(); }
Asset::AssetServiceStats EngineRuntime::AssetStats() const noexcept { return impl_->AssetStats(); }
std::size_t EngineRuntime::RenderContentMetadataBytes() const noexcept { return impl_->RenderContentMetadataBytes(); }
const Core::DiagnosticRecorder& EngineRuntime::Diagnostics() const noexcept { return impl_->Diagnostics(); }

} // namespace JetEngine::EngineRuntime
