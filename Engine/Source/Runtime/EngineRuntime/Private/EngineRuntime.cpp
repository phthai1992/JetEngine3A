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

#include <cmath>
#include <cstdio>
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
    case Application::ReloadReason::SurfaceRecreated: return false;
    case Application::ReloadReason::Shutdown: return true;
    }
    return false;
}

} // namespace

class EngineRuntime::Impl final {
public:
    Impl(GraphicsRHI::IGraphicsDevice& graphics, GameInstanceFactory factory,
         RuntimeSessionGeneration generation, RuntimeFailureInjection failureInjection)
        : graphics_(graphics), factory_(factory), sessionGeneration_(generation),
          failureInjection_(failureInjection) {
        Record("Constructed");
    }

    Core::RuntimeResult Initialize(const Application::ApplicationLaunchDesc& launch) {
        if (auto result = ValidateOperation(LifecycleOperation::Initialize, "Initialize"); !result) {
            return result;
        }
        Record("Initialize.Begin");
        if (ConsumeFailure(RuntimeFailureStage::Initialize)) {
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InjectedFailure, "Initialize",
                "Automation injected a failure at Initialize."));
        }
        if (!launch.IsUsable()) {
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidArgument, "Initialize",
                "Application launch descriptor is not usable."));
        }

        Record("EngineServices.Initialize");
        auto result = graphics_.Initialize();
        if (!result) { return RollbackFailedInitialize(result); }
        graphicsInitialized_ = true;
        // The session's one snapshot buffer: capacity reserved to the cap
        // here and never released, so no frame -- including the first --
        // allocates to build the snapshot (research R6).
        renderScene_.items.reserve(RenderCore::kMaxItems);

        if (!factory_) {
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::GameFailure, "GameInstance.Create",
                "No game instance factory was supplied."));
        }
        gameInstance_ = factory_();
        if (!gameInstance_) {
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::GameFailure, "GameInstance.Create",
                "The selected game factory returned no instance."));
        }

        Record("Game.Init");
        result = gameInstance_->OnInit(GameInstanceContext{sessionGeneration_, *Owner()});
        if (!result) { return RollbackFailedInitialize(result); }
        gameInitialized_ = true;
        sessionState_ = SessionState::Initialized;

        World::WorldDesc startupWorld = gameInstance_->StartupWorld();
        if (!startupWorld.IsUsable()) {
            return RollbackFailedInitialize(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidArgument, "StartupWorld",
                "The startup world descriptor is not usable."));
        }
        result = worldContext_.RequestOpenWorld(std::move(startupWorld));
        if (!result) { return RollbackFailedInitialize(result); }
        EnterPhase(FramePhase::WorldTransition);
        Record("WorldTransition.Begin");
        {
            const ObjectRuntime::ObjectTable::SafePointScope safePoint(objectTable_);
            result = worldContext_.ApplyPendingTransition(*gameInstance_);
        }
        ClearPhase();
        if (!result) { return RollbackFailedInitialize(result); }

        sessionState_ = SessionState::Running;
        Record("Initialize.Complete");
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult LoadRenderSurface(Application::ReloadReason reason,
                                          GraphicsRHI::RenderSurfaceDesc surface) {
        if (auto result = ValidateThread("LoadRenderSurface"); !result) { return result; }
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
        auto result = graphics_.LoadRenderSurface(surface);
        if (!result) { return CleanupFailure(result); }
        surface_ = surface;
        surfaceGeneration_ = surface.generation;
        surfaceState_ = SurfaceState::Loaded;

        Record("SceneRenderer.SurfaceLoaded");
        result = sceneRendererLoaded_ ? sceneRenderer_.LoadSurface(surface_)
                                      : sceneRenderer_.Initialize(graphics_, surface_);
        if (!result) { return CleanupFailure(result); }
        sceneRendererLoaded_ = true;
        (void)reason;
        Record("LoadRenderSurface.Complete");
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult Tick(double realDeltaSeconds, const Application::InputSnapshot& input) {
        if (auto result = ValidateOperation(LifecycleOperation::Tick, "Tick"); !result) {
            return result;
        }
        if (!std::isfinite(realDeltaSeconds) || realDeltaSeconds < 0.0) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Tick",
                                                "Delta time must be finite and non-negative.");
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
            (void)std::snprintf(
                inputMessage, sizeof(inputMessage), "sampleSequence=%llu",
                static_cast<unsigned long long>(committedInput_.sampleSequence));
            Record("InputSnapshot", Core::DiagnosticOutcome::Success, inputMessage);
        }

        EnterPhase(FramePhase::WorldTransition);
        // The engine's other safe point: this phase runs before Tick, so no
        // traversal is in flight while a World is created or destroyed.
        auto transition = [this]() {
            const ObjectRuntime::ObjectTable::SafePointScope safePoint(objectTable_);
            return worldContext_.ApplyPendingTransition(*gameInstance_);
        }();
        Record("WorldTransition", transition ? Core::DiagnosticOutcome::Success
                                             : Core::DiagnosticOutcome::Failure,
               transition ? nullptr : transition.Message().c_str());
        if (!transition) { ClearPhase(); return transition; }

        Application::FrameTime time{};
        time.realDeltaSeconds = realDeltaSeconds;
        time.deltaSeconds = paused_ ? 0.0 : realDeltaSeconds * timeDilation_;
        time.tickIndex = tickIndex_;
        time.frameIndex = frameIndex_;
        time.paused = paused_;
        EnterPhase(FramePhase::Tick);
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
            time, committedInput_, worldContext_.CurrentWorld(), &gameDiagnosticSink_});
        Record("Game.Tick", gameResult ? Core::DiagnosticOutcome::Success
                                       : Core::DiagnosticOutcome::Failure);
        if (!gameResult) { ClearPhase(); return gameResult; }
        ++tickIndex_;

        EnterPhase(FramePhase::DeferredRelease);
        {
            // One of the engine's two safe points: this phase runs after Tick
            // and before Extract, so nothing is traversing object or entity
            // storage while it executes (contract C5).
            const ObjectRuntime::ObjectTable::SafePointScope safePoint(objectTable_);
            // Step 1, ahead of the World release flush on purpose: an object
            // destroyed here whose destructor releases an entity has that
            // release applied by step 2, in this same frame rather than the
            // next (ADR-0011, contract C7).
            objectTable_.FlushPendingDestroy();
            Record("ObjectRelease");
            worldContext_.FlushCurrentWorldRelease();
            Record("DeferredRelease");
            // Last, always: the World must be fully settled before Extract
            // reads it.
            worldContext_.SettleCurrentWorldTransforms();
            Record("World.TransformSettle");
        }
        ClearPhase();
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult RenderFrame() {
        if (auto result = ValidateThread("RenderFrame"); !result) { return result; }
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
            if (const World::World* world = worldContext_.CurrentWorld()) {
                const ViewpointDesc viewpoint = gameInstance_->CurrentViewpoint();
                Record("Game.CurrentViewpoint");
                Math::Mat4 viewpointWorld = Math::Mat4::identity();
                // The extent is guarded before resolving -- a zero-sized
                // extent divides to an infinite or NaN aspect -- and
                // MakePerspective's non-finite rejection backs it up. An
                // invalid viewpoint entity fails the placement read, leaving
                // the identity view and an empty snapshot: a defined frame
                // that draws nothing, never an undefined view.
                if (surface_.HasDrawableExtent() &&
                    world->GetWorldMatrix(viewpoint.entity, viewpointWorld)) {
                    RenderCore::RenderView view{};
                    view.view = RenderCore::MakeViewFromWorld(viewpointWorld);
                    view.projection = RenderCore::MakePerspective(
                        viewpoint.verticalFovRadians,
                        static_cast<float>(surface_.width) / static_cast<float>(surface_.height),
                        viewpoint.nearPlane, viewpoint.farPlane);
                    builder.SetView(view);
                    world->ExtractRenderScene(builder);
                    Record("World.ExtractRenderScene");
                    // FR-017: the drop is observable to diagnostics, not
                    // merely queryable on the builder.
                    char dropMessage[64] = {};
                    (void)std::snprintf(dropMessage, sizeof(dropMessage),
                                        "droppedItems=%llu;itemCount=%llu",
                                        static_cast<unsigned long long>(builder.DroppedCount()),
                                        static_cast<unsigned long long>(builder.ItemCount()));
                    Record("Extract.DroppedItems", Core::DiagnosticOutcome::Success, dropMessage);
                }
            }
        }
        Record("Extract");

        EnterPhase(FramePhase::Render);
        GraphicsRHI::FrameContext frame;
        const auto acquire = graphics_.AcquireFrame(frameIndex_, frame);
        if (acquire.WasSkipped()) {
            EnterPhase(FramePhase::Present);
            Record("FrameAcquire.Skipped", Core::DiagnosticOutcome::Skipped);
            ClearPhase();
            return Core::RuntimeResult::Success();
        }
        if (!acquire.IsReady()) { ClearPhase(); return acquire.result; }
        Record("Graphics.AcquireFrame");

        auto result = sceneRenderer_.Render(renderScene_, frame);
        if (!result) {
            graphics_.DiscardFrame(frame);
            ClearPhase();
            return result;
        }
        Record("SceneRenderer.RenderFrame");

        EnterPhase(FramePhase::Present);
        result = graphics_.SubmitFrame(frame);
        if (!result) { ClearPhase(); return result; }
        Record("Present");
        ++frameIndex_;

        EnterPhase(FramePhase::EndFrame);
        Record("EndFrame");
        ClearPhase();
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult BeginShutdown() {
        if (auto result = ValidateThread("BeginShutdown"); !result) { return result; }
        if (!IsTransitionAllowed(LifecycleOperation::BeginShutdown, sessionState_, surfaceState_)) {
            // Only Terminated is disallowed; already-terminated shutdown is a
            // safe idempotent no-op, not a failure.
            return Core::RuntimeResult::Success();
        }
        if (sessionState_ == SessionState::ShuttingDown) {
            return Core::RuntimeResult::Success();
        }

        sessionState_ = SessionState::ShuttingDown;
        Record("BeginShutdown");
        Core::RuntimeResult result = Core::RuntimeResult::Success();
        if (gameInitialized_ && gameInstance_) {
            Record("Graphics.WaitIdle");
            result = graphics_.WaitIdle();
            graphicsIdleForShutdown_ = result.Succeeded();
            CloseWorldOutsideTheFrame();
            Record("World.Closed");
        }
        return result;
    }

    Core::RuntimeResult UnloadRenderSurface(Application::ReloadReason reason) {
        if (auto result = ValidateThread("UnloadRenderSurface"); !result) { return result; }
        if (surfaceState_ != SurfaceState::Loaded) { return Core::RuntimeResult::Success(); }
        if (!IsTransitionAllowed(LifecycleOperation::UnloadRenderSurface, sessionState_,
                                 surfaceState_)) {
            return Invalid("UnloadRenderSurface", "not Terminated, with a loaded surface");
        }

        const bool shutdown = EndsRuntimeSession(reason);
        Record("UnloadRenderSurface.Begin");
        Record("SceneRenderer.SurfaceUnloading");
        sceneRenderer_.UnloadSurface(surface_.generation);
        if (!shutdown || !graphicsIdleForShutdown_) {
            Record("Graphics.WaitIdle");
            auto result = graphics_.WaitIdle();
            if (!result) { return result; }
        }
        Record("GraphicsSurface.Unload");
        graphics_.UnloadRenderSurface(surface_.generation);
        surfaceState_ = SurfaceState::None;
        surface_ = {};
        Record("UnloadRenderSurface.Complete");
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult FinalizeShutdown() {
        if (auto result = ValidateThread("FinalizeShutdown"); !result) { return result; }
        if (sessionState_ == SessionState::Terminated) { return Core::RuntimeResult::Success(); }

        Core::RuntimeResult firstFailure = BeginShutdown();
        if (surfaceState_ == SurfaceState::Loaded) {
            auto unload = UnloadRenderSurface(Application::ReloadReason::Shutdown);
            if (firstFailure && !unload) { firstFailure = std::move(unload); }
        }
        if (gameInitialized_ && gameInstance_) {
            Record("Game.Shutdown");
            gameInstance_->OnShutdown();
        }
        gameInstance_.reset();
        gameInitialized_ = false;
        if (graphicsInitialized_) {
            // Renderer-owned GPU resources are released strictly before the
            // graphics device is shut down.
            sceneRenderer_.Shutdown();
            sceneRendererLoaded_ = false;
            Record("EngineServices.Finalize");
            graphics_.Shutdown();
            graphicsInitialized_ = false;
        }
        sessionState_ = SessionState::Terminated;
        Record("FinalizeShutdown");
        return firstFailure;
    }

    Core::RuntimeResult RequestOpenWorld(World::WorldDesc desc) {
        if (auto result = ValidateOperation(LifecycleOperation::RequestOpenWorld,
                                            "RequestOpenWorld");
            !result) {
            return result;
        }
        return worldContext_.RequestOpenWorld(std::move(desc));
    }

    [[nodiscard]] World::World* CurrentWorld() noexcept { return worldContext_.CurrentWorld(); }

    [[nodiscard]] ObjectRuntime::ObjectTable& Objects() noexcept { return objectTable_; }
    [[nodiscard]] ObjectRuntime::ClassRegistry& Classes() noexcept { return classRegistry_; }

    void SetPaused(bool paused) noexcept { paused_ = paused; }
    void SetTimeDilation(double dilation) noexcept { timeDilation_ = dilation < 0.0 ? 0.0 : dilation; }

    [[nodiscard]] SessionState Session() const noexcept { return sessionState_; }
    [[nodiscard]] SurfaceState Surface() const noexcept { return surfaceState_; }
    [[nodiscard]] const Application::InputSnapshot& CurrentInput() const noexcept {
        return committedInput_;
    }

    [[nodiscard]] bool CanTick() const noexcept { return sessionState_ == SessionState::Running; }
    [[nodiscard]] bool CanRender() const noexcept {
        return CanTick() && surfaceState_ == SurfaceState::Loaded;
    }

    [[nodiscard]] RuntimeSessionGeneration SessionGeneration() const noexcept {
        return sessionGeneration_;
    }
    [[nodiscard]] std::uint64_t SurfaceGeneration() const noexcept { return surfaceGeneration_; }
    [[nodiscard]] std::uint64_t GameWorldId() const noexcept {
        const auto* world = worldContext_.CurrentWorld();
        return world ? world->Id().Value() : 0;
    }
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    [[nodiscard]] const Core::DiagnosticRecorder& Diagnostics() const noexcept {
        return diagnostics_;
    }
#endif

    // Stamped with the same session, surface, world, and executing-phase
    // context as an engine-authored event -- a game cannot claim a phase it
    // did not run in -- but flagged game-authored so consumers never mistake
    // it for an engine lifecycle stage.
    void RecordGameDiagnostic(const char* stage, const char* message) noexcept {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        diagnostics_.Record(stage != nullptr ? stage : "Game.Diagnostic",
                            Core::DiagnosticOutcome::Success, sessionGeneration_,
                            surfaceGeneration_, message,
                            currentPhase_ ? FramePhaseName(*currentPhase_) : "",
                            worldContext_.Generation(), /*gameAuthored=*/true);
#else
        (void)stage;
        (void)message;
#endif
    }

    // The engine's implementation of the game-facing diagnostic seat. Kept as
    // a separate object so IGameInstance.h needs no EngineRuntime declaration
    // and stays free of every graphics type.
    class GameDiagnosticSink final : public IGameDiagnosticSink {
    public:
        explicit GameDiagnosticSink(Impl& impl) noexcept : impl_(impl) {}
        void Record(const char* stage, const char* message) noexcept override {
            impl_.RecordGameDiagnostic(stage, message);
        }

    private:
        Impl& impl_;
    };

    void SetOwner(EngineRuntime* owner) noexcept { owner_ = owner; }

private:
    [[nodiscard]] EngineRuntime* Owner() const noexcept { return owner_; }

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
        if (auto result = ValidateThread(stage); !result) { return result; }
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
        if (failureConsumed_ || failureInjection_.Stage() != stage) { return false; }
        failureConsumed_ = true;
        return true;
#else
        (void)stage;
        return false;
#endif
    }

    Core::RuntimeResult CleanupFailure(const Core::RuntimeResult& failure) {
        Record(failure.Stage().c_str(), Core::DiagnosticOutcome::Failure, failure.Message().c_str());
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
        Record(failure.Stage().c_str(), Core::DiagnosticOutcome::Failure, failure.Message().c_str());
        if (gameInitialized_ && gameInstance_) {
            // The world close is a no-op if the startup World never opened --
            // but the flush inside is not. A transition that failed while
            // populating has already given the game OnWorldClosing, and what it
            // recorded there has no later frame to be applied in.
            CloseWorldOutsideTheFrame();
            Record("Game.Shutdown");
            gameInstance_->OnShutdown();
        }
        gameInstance_.reset();
        gameInitialized_ = false;
        if (graphicsInitialized_) {
            Record("EngineServices.Finalize");
            graphics_.Shutdown();
            graphicsInitialized_ = false;
        }
        sessionState_ = SessionState::Constructed;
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
    void CloseWorldOutsideTheFrame() {
        const ObjectRuntime::ObjectTable::SafePointScope safePoint(objectTable_);
        worldContext_.CloseCurrentWorld(*gameInstance_);
        objectTable_.FlushPendingDestroy();
    }

    // The single source of truth for "what phase is actually executing right
    // now". Record() reads this rather than accepting a phase literal at the
    // call site, so a diagnostic event's phase can never drift from where it
    // was actually recorded. Empty (nullopt) outside the Tick/RenderFrame
    // frame-phase sequence (e.g. during Initialize or shutdown).
    void EnterPhase(FramePhase phase) noexcept { currentPhase_ = phase; }
    void ClearPhase() noexcept { currentPhase_.reset(); }

    void Record(const char* stage, Core::DiagnosticOutcome outcome = Core::DiagnosticOutcome::Success,
                const char* message = nullptr) {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        diagnostics_.Record(stage, outcome, sessionGeneration_, surfaceGeneration_, message,
                            currentPhase_ ? FramePhaseName(*currentPhase_) : "",
                            worldContext_.Generation());
#else
        (void)stage;
        (void)outcome;
        (void)message;
#endif
    }

    GraphicsRHI::IGraphicsDevice& graphics_;
    GameInstanceFactory factory_ = nullptr;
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
    GameInstancePtr gameInstance_;
    WorldContext worldContext_;
    Renderer::SceneRenderer sceneRenderer_;
    // The session's single snapshot buffer, refilled every frame; valid from
    // the start of Extract to the end of Render in the same frame.
    RenderCore::RenderScene renderScene_;
    GraphicsRHI::RenderSurfaceDesc surface_{};
    // The frame's committed input, assigned by value during
    // FramePhase::Input and lent to every reader in that frame.
    // Default-constructed, so a session that has never ticked reports a
    // defined sample rather than uninitialized memory (contract C12).
    Application::InputSnapshot committedInput_{};
    RuntimeSessionGeneration sessionGeneration_ = 0;
    std::uint64_t surfaceGeneration_ = 0;
    std::uint64_t tickIndex_ = 0;
    std::uint64_t frameIndex_ = 0;
    SessionState sessionState_ = SessionState::Constructed;
    SurfaceState surfaceState_ = SurfaceState::None;
    RuntimeFailureInjection failureInjection_{};
    GameDiagnosticSink gameDiagnosticSink_{*this};
    EngineRuntime* owner_ = nullptr;
#if JETENGINE_ENABLE_THREAD_VALIDATION
    std::thread::id ownerThread_ = std::this_thread::get_id();
#endif
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    Core::DiagnosticRecorder diagnostics_;
#endif
    std::optional<FramePhase> currentPhase_;
    double timeDilation_ = 1.0;
    bool graphicsInitialized_ = false;
    bool gameInitialized_ = false;
    bool failureConsumed_ = false;
    bool graphicsIdleForShutdown_ = false;
    bool paused_ = false;
    bool sceneRendererLoaded_ = false;
};

EngineRuntime::EngineRuntime(GraphicsRHI::IGraphicsDevice& graphicsDevice,
                             GameInstanceFactory gameFactory,
                             RuntimeSessionGeneration sessionGeneration,
                             RuntimeFailureInjection failureInjection)
    : impl_(std::make_unique<Impl>(graphicsDevice, gameFactory, sessionGeneration,
                                  failureInjection)) {
    impl_->SetOwner(this);
}

EngineRuntime::~EngineRuntime() {
    if (impl_) { (void)impl_->FinalizeShutdown(); }
}

Core::RuntimeResult EngineRuntime::Initialize(const Application::ApplicationLaunchDesc& launch) {
    return impl_->Initialize(launch);
}

Core::RuntimeResult EngineRuntime::LoadRenderSurface(Application::ReloadReason reason,
                                                     GraphicsRHI::RenderSurfaceDesc surface) {
    return impl_->LoadRenderSurface(reason, std::move(surface));
}

Core::RuntimeResult EngineRuntime::Tick(double realDeltaSeconds,
                                        const Application::InputSnapshot& input) {
    return impl_->Tick(realDeltaSeconds, input);
}

Core::RuntimeResult EngineRuntime::RenderFrame() { return impl_->RenderFrame(); }
Core::RuntimeResult EngineRuntime::BeginShutdown() { return impl_->BeginShutdown(); }

Core::RuntimeResult EngineRuntime::UnloadRenderSurface(Application::ReloadReason reason) {
    return impl_->UnloadRenderSurface(reason);
}

Core::RuntimeResult EngineRuntime::FinalizeShutdown() { return impl_->FinalizeShutdown(); }

Core::RuntimeResult EngineRuntime::RequestOpenWorld(World::WorldDesc desc) {
    return impl_->RequestOpenWorld(std::move(desc));
}

World::World* EngineRuntime::CurrentWorld() noexcept { return impl_->CurrentWorld(); }

ObjectRuntime::ObjectTable& EngineRuntime::Objects() noexcept { return impl_->Objects(); }
ObjectRuntime::ClassRegistry& EngineRuntime::Classes() noexcept { return impl_->Classes(); }

const Application::InputSnapshot& EngineRuntime::CurrentInput() const noexcept {
    return impl_->CurrentInput();
}

ObjectRuntime::ObjectTable& SessionObjects(EngineRuntime& engine) noexcept {
    return engine.Objects();
}

ObjectRuntime::ClassRegistry& SessionClasses(EngineRuntime& engine) noexcept {
    return engine.Classes();
}

const Application::InputSnapshot& SessionInput(EngineRuntime& engine) noexcept {
    return engine.CurrentInput();
}

void EngineRuntime::SetPaused(bool paused) noexcept { impl_->SetPaused(paused); }
void EngineRuntime::SetTimeDilation(double dilation) noexcept { impl_->SetTimeDilation(dilation); }

SessionState EngineRuntime::Session() const noexcept { return impl_->Session(); }
SurfaceState EngineRuntime::Surface() const noexcept { return impl_->Surface(); }
bool EngineRuntime::CanTick() const noexcept { return impl_->CanTick(); }
bool EngineRuntime::CanRender() const noexcept { return impl_->CanRender(); }

RuntimeSessionGeneration EngineRuntime::SessionGeneration() const noexcept {
    return impl_->SessionGeneration();
}
std::uint64_t EngineRuntime::SurfaceGeneration() const noexcept {
    return impl_->SurfaceGeneration();
}
std::uint64_t EngineRuntime::GameWorldId() const noexcept { return impl_->GameWorldId(); }
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
const Core::DiagnosticRecorder& EngineRuntime::Diagnostics() const noexcept {
    return impl_->Diagnostics();
}
#endif

} // namespace JetEngine::EngineRuntime
