#include "EngineRuntime.h"

#include <cmath>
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
    Impl(GraphicsRHI::IGraphicsDevice& graphics, GameRuntimeClientFactory factory,
         RuntimeSessionGeneration generation, RuntimeFailureInjection failureInjection)
        : graphics_(graphics), factory_(factory), sessionGeneration_(generation),
          failureInjection_(failureInjection) {
        Record("Constructed");
    }

    Core::RuntimeResult Initialize(const Application::ApplicationLaunchDesc& launch) {
        if (auto result = ValidateCall("Initialize", RuntimeSessionState::Constructed); !result) {
            return result;
        }
        Record("Initialize.Begin");
        if (ConsumeFailure(RuntimeFailureStage::Initialize)) {
            return CleanupFailure(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InjectedFailure, "Initialize",
                "Automation injected a failure at Initialize."));
        }
        if (!launch.IsUsable()) {
            return CleanupFailure(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::InvalidArgument, "Initialize",
                "Application launch descriptor is not usable."));
        }

        Record("EngineServices.Initialize");
        auto result = graphics_.Initialize();
        if (!result) { return CleanupFailure(result); }
        graphicsInitialized_ = true;

        if (!factory_) {
            return CleanupFailure(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::GameFailure, "GameClient.Create",
                "No game runtime client factory was supplied."));
        }
        client_ = factory_();
        if (!client_) {
            return CleanupFailure(Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::GameFailure, "GameClient.Create",
                "The selected game factory returned no client."));
        }

        Record("Game.Start");
        result = client_->OnStart(GameStartupContext{sessionGeneration_, graphics_});
        if (!result) { return CleanupFailure(result); }
        gameStarted_ = true;
        state_ = RuntimeSessionState::Initialized;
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
        if (state_ != RuntimeSessionState::Initialized || surface.generation == 0 ||
            surface.generation <= surfaceGeneration_) {
            return Invalid("LoadRenderSurface", "Initialized with a newer non-zero surface generation");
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
        surfaceLoaded_ = true;

        Record("Game.SurfaceLoaded");
        result = client_->OnRenderSurfaceLoaded(GameRenderSurfaceContext{reason, surface_});
        if (!result) { return CleanupFailure(result); }
        state_ = RuntimeSessionState::Running;
        Record("LoadRenderSurface.Complete");
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult Tick(double deltaTime, const Application::InputSnapshot& input) {
        if (auto result = ValidateCall("Tick", RuntimeSessionState::Running); !result) { return result; }
        if (!std::isfinite(deltaTime) || deltaTime < 0.0) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Tick",
                                                "Delta time must be finite and non-negative.");
        }
        Record("InputSnapshot");
        Record("Game.Tick");
        auto result = client_->OnTick(GameTickContext{frameNumber_, deltaTime, input});
        if (!result) { (void)BeginShutdown(); }
        return result;
    }

    Core::RuntimeResult RenderFrame() {
        if (auto result = ValidateThread("RenderFrame"); !result) { return result; }
        if (state_ != RuntimeSessionState::Running || !surfaceLoaded_ || !surface_.IsUsable()) {
            Record("RenderFrame.Skipped", Core::DiagnosticOutcome::Skipped);
            return Core::RuntimeResult::Success();
        }

        Record("RenderExtraction");
        GraphicsRHI::FrameContext frame;
        const auto acquire = graphics_.AcquireFrame(frameNumber_, frame);
        if (acquire.WasSkipped()) {
            Record("FrameAcquire.Skipped", Core::DiagnosticOutcome::Skipped);
            return Core::RuntimeResult::Success();
        }
        if (!acquire.IsReady()) { return acquire.result; }
        Record("FrameAcquire");

        GameRenderContext renderContext{frame};
        auto result = client_->OnRenderFrame(renderContext);
        if (!result) {
            graphics_.DiscardFrame(frame);
            (void)BeginShutdown();
            return result;
        }
        Record("RenderCommands");
        result = graphics_.SubmitFrame(frame);
        if (!result) { return result; }
        Record("Submission");
        ++frameNumber_;
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult BeginShutdown() {
        if (auto result = ValidateThread("BeginShutdown"); !result) { return result; }
        if (state_ == RuntimeSessionState::Terminated || state_ == RuntimeSessionState::ShuttingDown) {
            return Core::RuntimeResult::Success();
        }

        state_ = RuntimeSessionState::ShuttingDown;
        Record("BeginShutdown");
        Core::RuntimeResult result = Core::RuntimeResult::Success();
        if (gameStarted_ && client_) {
            Record("Graphics.WaitIdle");
            result = graphics_.WaitIdle();
            graphicsIdleForShutdown_ = result.Succeeded();
            Record("Game.Stop");
            client_->OnStop();
            gameStarted_ = false;
        }
        return result;
    }

    Core::RuntimeResult UnloadRenderSurface(Application::ReloadReason reason) {
        if (auto result = ValidateThread("UnloadRenderSurface"); !result) { return result; }
        if (!surfaceLoaded_) { return Core::RuntimeResult::Success(); }

        const bool shutdown = EndsRuntimeSession(reason);
        if ((shutdown && state_ != RuntimeSessionState::ShuttingDown) ||
            (!shutdown && state_ != RuntimeSessionState::Running)) {
            return Invalid("UnloadRenderSurface", shutdown ? "ShuttingDown" : "Running");
        }

        Record("UnloadRenderSurface.Begin");
        if (client_) {
            Record("Game.SurfaceUnloading");
            client_->OnRenderSurfaceUnloading(GameRenderSurfaceContext{reason, surface_});
        }
        if (!shutdown || !graphicsIdleForShutdown_) {
            Record("Graphics.WaitIdle");
            auto result = graphics_.WaitIdle();
            if (!result) { return result; }
        }
        Record("GraphicsSurface.Unload");
        graphics_.UnloadRenderSurface(surface_.generation);
        surfaceLoaded_ = false;
        surface_ = {};
        if (!shutdown) { state_ = RuntimeSessionState::Initialized; }
        Record("UnloadRenderSurface.Complete");
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult FinalizeShutdown() {
        if (auto result = ValidateThread("FinalizeShutdown"); !result) { return result; }
        if (state_ == RuntimeSessionState::Terminated) { return Core::RuntimeResult::Success(); }

        Core::RuntimeResult firstFailure = BeginShutdown();
        if (surfaceLoaded_) {
            auto unload = UnloadRenderSurface(Application::ReloadReason::Shutdown);
            if (firstFailure && !unload) { firstFailure = std::move(unload); }
        }
        client_.reset();
        if (graphicsInitialized_) {
            Record("EngineServices.Finalize");
            graphics_.Shutdown();
            graphicsInitialized_ = false;
        }
        state_ = RuntimeSessionState::Terminated;
        Record("FinalizeShutdown");
        return firstFailure;
    }

    [[nodiscard]] RuntimeSessionState State() const noexcept { return state_; }
    [[nodiscard]] RuntimeSessionGeneration SessionGeneration() const noexcept {
        return sessionGeneration_;
    }
    [[nodiscard]] std::uint64_t SurfaceGeneration() const noexcept { return surfaceGeneration_; }
    [[nodiscard]] std::uint64_t GameWorldId() const noexcept {
        return client_ ? client_->StableWorldId() : 0;
    }
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    [[nodiscard]] const Core::DiagnosticRecorder& Diagnostics() const noexcept { return diagnostics_; }
#endif

private:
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

    Core::RuntimeResult ValidateCall(const char* stage, RuntimeSessionState expected) const {
        if (auto result = ValidateThread(stage); !result) { return result; }
        return state_ == expected ? Core::RuntimeResult::Success()
                                  : Invalid(stage, "the required lifecycle state");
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

    void Record(const char* stage,
                Core::DiagnosticOutcome outcome = Core::DiagnosticOutcome::Success,
                const char* message = nullptr) {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        diagnostics_.Record(stage, outcome, sessionGeneration_, surfaceGeneration_, message);
#else
        (void)stage;
        (void)outcome;
        (void)message;
#endif
    }

    GraphicsRHI::IGraphicsDevice& graphics_;
    GameRuntimeClientFactory factory_ = nullptr;
    GameRuntimeClientPtr client_;
    GraphicsRHI::RenderSurfaceDesc surface_{};
    RuntimeSessionGeneration sessionGeneration_ = 0;
    std::uint64_t surfaceGeneration_ = 0;
    std::uint64_t frameNumber_ = 0;
    RuntimeSessionState state_ = RuntimeSessionState::Constructed;
    RuntimeFailureInjection failureInjection_{};
#if JETENGINE_ENABLE_THREAD_VALIDATION
    std::thread::id ownerThread_ = std::this_thread::get_id();
#endif
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    Core::DiagnosticRecorder diagnostics_;
#endif
    bool graphicsInitialized_ = false;
    bool gameStarted_ = false;
    bool surfaceLoaded_ = false;
    bool failureConsumed_ = false;
    bool graphicsIdleForShutdown_ = false;
};

EngineRuntime::EngineRuntime(GraphicsRHI::IGraphicsDevice& graphicsDevice,
                             GameRuntimeClientFactory gameFactory,
                             RuntimeSessionGeneration sessionGeneration,
                             RuntimeFailureInjection failureInjection)
    : impl_(std::make_unique<Impl>(graphicsDevice, gameFactory, sessionGeneration,
                                  failureInjection)) {}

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

Core::RuntimeResult EngineRuntime::Tick(double deltaTimeSeconds,
                                        const Application::InputSnapshot& input) {
    return impl_->Tick(deltaTimeSeconds, input);
}

Core::RuntimeResult EngineRuntime::RenderFrame() { return impl_->RenderFrame(); }
Core::RuntimeResult EngineRuntime::BeginShutdown() { return impl_->BeginShutdown(); }

Core::RuntimeResult EngineRuntime::UnloadRenderSurface(Application::ReloadReason reason) {
    return impl_->UnloadRenderSurface(reason);
}

Core::RuntimeResult EngineRuntime::FinalizeShutdown() { return impl_->FinalizeShutdown(); }
RuntimeSessionState EngineRuntime::State() const noexcept { return impl_->State(); }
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
