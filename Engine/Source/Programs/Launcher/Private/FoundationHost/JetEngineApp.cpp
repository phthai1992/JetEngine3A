#include "BuildConfig.h"
#if JETENGINE_ENABLE_AUTOMATION
#include "AutomationOptions.h"
#endif
#include "ForgeInputSource.h"
#include "FoundationHostLifecyclePolicy.h"
#include "InputFocusTracker.h"
#include "InputSampleAssembler.h"
#include "LauncherProjectBootstrap.h"

#include "EngineRuntime.h"
#include "ForgeGraphicsDevice.h"

#include "Common_3/Application/Interfaces/IApp.h"
#include "Common_3/OS/Interfaces/IOperatingSystem.h"
#include "Common_3/Utilities/Interfaces/IFileSystem.h"
#include "Common_3/Utilities/Interfaces/ILog.h"

#include <cstdint>
#include <cstdio>
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
#include <chrono>
#include <filesystem>
#include <fstream>
#endif
#include <memory>
#include <string>
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
#include <utility>
#include <vector>
#endif

namespace JetEngine::Launcher::Private {
namespace {

struct HostLifecycleEvent final {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    std::string stage;
    std::string reason;
    std::string outcome{"Success"};
    std::uint64_t sessionGeneration = 0;
    std::uint64_t surfaceGeneration = 0;
    std::uint64_t worldId = 0;
    std::uint64_t worldGeneration = 0;
#endif
};

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
// A game-authored diagnostic, forwarded verbatim from the engine's recorder.
// The host cannot produce these itself: an entity identity belongs to the game
// that created it, so the payload is opaque here and is only carried through
// to the trace for the integration scripts to assert on.
struct GameDiagnosticEvent final {
    std::uint64_t sequence = 0;
    std::string stage;
    std::string phase;
    std::uint64_t sessionGeneration = 0;
    std::uint64_t surfaceGeneration = 0;
    std::uint64_t worldGeneration = 0;
    std::string message;
};
#endif

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || \
    (defined(ANDROID) && defined(JETENGINE_DEBUG))
std::string JsonEscape(const std::string& value) {
    std::string result;
    for (char character : value) {
        if (character == '\\' || character == '"') { result.push_back('\\'); }
        if (character == '\n') { result += "\\n"; } else { result.push_back(character); }
    }
    return result;
}
#endif

constexpr FoundationHostPlatform CurrentHostPlatform() noexcept {
#if defined(ANDROID)
    return FoundationHostPlatform::Android;
#else
    return FoundationHostPlatform::Windows;
#endif
}

} // namespace

class JetEngineApp final : public IApp {
public:
    JetEngineApp() noexcept : lifecyclePolicy_(CurrentHostPlatform()) {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        applicationConstructedAt_ = std::chrono::steady_clock::now();
#endif
        mSettings.mWidth = 1280;
        mSettings.mHeight = 720;
        mSettings.mDragToResize = true;
        mSettings.mCentered = true;
    }

    bool Init() override {
        if (!bootstrapInitialized_) {
            bootstrap_ = BuildLauncherProjectBootstrap(IApp::argc, IApp::argv);
#if JETENGINE_ENABLE_AUTOMATION
            automation_ = bootstrap_.automation;
#endif
            bootstrapInitialized_ = true;
        }
        const std::uint64_t nextSessionGeneration = lifecyclePolicy_.SessionGeneration() + 1;
#if JETENGINE_ENABLE_AUTOMATION
        sessionFrames_ = 0;
#endif
        presentationPending_ = false;
        shutdownLifecycleRecorded_ = false;
        worldCloseLifecycleRecorded_ = false;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        std::filesystem::create_directories("Captures");
        std::filesystem::create_directories("Lifecycle");
#endif
        fsSetPathForResourceDir(pSystemFileIO, RD_SCREENSHOTS, "Captures/");

        graphics_ = ForgeBackend::CreateForgeGraphicsDevice();
#if JETENGINE_ENABLE_AUTOMATION
        const auto failureStage = automation_.FailureStage() == AutomationFailureStage::Initialize
            ? EngineRuntime::RuntimeFailureStage::Initialize
            : (automation_.FailureStage() == AutomationFailureStage::LoadSurface
                ? EngineRuntime::RuntimeFailureStage::LoadRenderSurface
                : EngineRuntime::RuntimeFailureStage::None);
#else
        constexpr auto failureStage = EngineRuntime::RuntimeFailureStage::None;
#endif
        runtime_ = std::make_unique<EngineRuntime::EngineRuntime>(*graphics_, bootstrap_.gameFactory,
                                                                  nextSessionGeneration,
                                                                  EngineRuntime::RuntimeFailureInjection{failureStage});
        auto result = runtime_->Initialize(bootstrap_.launch);
        if (!result) {
            Record("Initialize", {}, "Failure");
            RecordLifecycle("session.init", {}, "failure");
            RecordWorldCloseBeforeShutdown();
            (void)runtime_->FinalizeShutdown();
            AppendGameDiagnostics();
            WriteLifecycleReport();
            return false;
        }
        result = lifecyclePolicy_.CommitSessionInitialized(runtime_->GameWorldId());
        if (!result) {
            Record("Initialize", {}, "Failure");
            RecordLifecycle("session.init", {}, "failure");
            RecordWorldCloseBeforeShutdown();
            (void)runtime_->FinalizeShutdown();
            AppendGameDiagnostics();
            WriteLifecycleReport();
            return false;
        }
        RecordLifecycle("session.init", {}, "success");
        Record("Initialize");
        RegisterInputBindings();
        RecordWorldOpen();
        return true;
    }

    void Exit() override {
        if (runtime_) {
            if (lifecyclePolicy_.CanDraw()) {
                (void)lifecyclePolicy_.BeginSurfaceUnload();
                RecordWorldCloseBeforeShutdown();
                (void)runtime_->BeginShutdown();
                const auto unload = runtime_->UnloadRenderSurface(Application::ReloadReason::Shutdown);
                RecordLifecycle("surface.unload", "Shutdown",
                                unload ? "success" : "failure");
                if (unload) {
                    const auto clear = ForgeBackend::ClearForgeApplicationWindow(*graphics_);
                    RecordLifecycle("surface.clear", "Shutdown",
                                    clear ? "success" : "failure");
                }
            } else {
                RecordLifecycle("surface.unload", "Shutdown", "skipped");
                const auto clear = graphics_
                                       ? ForgeBackend::ClearForgeApplicationWindow(*graphics_)
                                       : Core::RuntimeResult::Success();
                RecordLifecycle("surface.clear", "Shutdown",
                                clear ? "skipped" : "failure");
            }
            RecordWorldCloseBeforeShutdown();
            const auto finalized = runtime_->FinalizeShutdown();
            RecordSessionShutdown(finalized ? "success" : "failure");
            Record("FinalizeShutdown");
            (void)lifecyclePolicy_.CommitFinalExit();
            AppendGameDiagnostics();
            runtime_.reset();
        }
        graphics_.reset();
        WriteLifecycleReport();
    }

    bool Load(ReloadDesc* reload) override {
        if (!runtime_ || !graphics_) { return false; }
        const auto reason = lifecyclePolicy_.ClassifyLoad(ToReloadKind(reload));
        const char* reasonName = ReasonName(reason);
        GraphicsRHI::RenderSurfaceDesc surface{};
        surface.width = static_cast<std::uint32_t>(mSettings.mWidth > 0 ? mSettings.mWidth : 0);
        surface.height = static_cast<std::uint32_t>(mSettings.mHeight > 0 ? mSettings.mHeight : 0);
        surface.generation = lifecyclePolicy_.SurfaceGeneration() + 1;
        if (!surface.HasDrawableExtent()) {
            Record("LoadRenderSurface.Skipped", reasonName, "Skipped");
            return true;
        }
        const auto window = pWindow
                                ? reinterpret_cast<std::uintptr_t>(pWindow->handle.window)
                                : std::uintptr_t{0};
        auto result = ForgeBackend::BindForgeApplicationWindow(*graphics_, window);
        RecordLifecycle("surface.bind", reasonName, result ? "success" : "failure");
        if (!result) {
            Record("BindRenderSurface", reasonName, "Failure");
            return false;
        }
        result = runtime_->LoadRenderSurface(reason, surface);
        if (!result) {
            RecordLifecycle("surface.load", reasonName, "failure");
            Record("LoadRenderSurface", reasonName, "Failure");
            Record("Game.Stop");
            const auto clear = ForgeBackend::ClearForgeApplicationWindow(*graphics_);
            RecordLifecycle("surface.clear", reasonName, clear ? "success" : "failure");
            RecordWorldCloseBeforeShutdown();
            const auto finalized = runtime_->FinalizeShutdown();
            RecordSessionShutdown(finalized ? "success" : "failure");
            (void)lifecyclePolicy_.CommitFinalExit();
            AppendGameDiagnostics();
            WriteLifecycleReport();
            return false;
        }
        result = lifecyclePolicy_.CommitSurfaceLoaded();
        if (!result) {
            (void)runtime_->UnloadRenderSurface(reason);
            (void)ForgeBackend::ClearForgeApplicationWindow(*graphics_);
            RecordLifecycle("surface.load", reasonName, "failure");
            return false;
        }
        presentationReason_ = reason;
        presentationPending_ = true;
        RecordLifecycle("surface.load", reasonName, "success");
        Record("LoadRenderSurface", reasonName);
        return true;
    }

    void Unload(ReloadDesc* reload) override {
        if (!runtime_ || !graphics_) { return; }
        const auto reason = lifecyclePolicy_.ClassifyUnload(ToReloadKind(reload));
        const char* reasonName = ReasonName(reason);
        // Every unload the host classifies is an interruption: the drawable
        // surface is going away, so from here until it comes back JetEngine
        // cannot see what the player is doing. Published here, at the same
        // point the reason is classified, so the release reaches the game
        // before any of the teardown below runs (FR-012).
        PublishInputInterruption(reasonName);
        presentationPending_ = false;
        if (!lifecyclePolicy_.CanDraw()) {
            RecordLifecycle("surface.unload", reasonName, "skipped");
            const auto clear = ForgeBackend::ClearForgeApplicationWindow(*graphics_);
            RecordLifecycle("surface.clear", reasonName, clear ? "skipped" : "failure");
            return;
        }
        (void)lifecyclePolicy_.BeginSurfaceUnload();
        if (reason == Application::ReloadReason::Shutdown) {
            RecordWorldCloseBeforeShutdown();
            (void)runtime_->BeginShutdown();
            Record("Game.Stop");
            Record("BeginShutdown");
        }
        const auto unload = runtime_->UnloadRenderSurface(reason);
        RecordLifecycle("surface.unload", reasonName, unload ? "success" : "failure");
        if (!unload) { return; }
        Record("GraphicsSurface.Unload", reasonName);
        Record("UnloadRenderSurface", reasonName);
        const auto clear = ForgeBackend::ClearForgeApplicationWindow(*graphics_);
        RecordLifecycle("surface.clear", reasonName, clear ? "success" : "failure");
    }

    void Update(float deltaTime) override {
        if (!runtime_ || !lifecyclePolicy_.CanDraw()) { return; }
        // Contract C7's third interruption trigger, and the only one that does
        // not arrive at Unload. The foundation reports focus as a per-frame
        // level on mSettings and routes it nowhere else: WM_KILLFOCUS assigns
        // that flag and schedules no reload, and the Windows input layer has no
        // focus handling at all, so its value array keeps the last key state
        // while the run loop keeps calling this function. Reading the flag here
        // is the whole of the host's focus knowledge.
        const auto focus = inputFocus_.Observe(mSettings.mFocused);
        // One sample per frame the host updates, and none for a frame it skips
        // -- the early return above is exactly what contract C1 describes, and
        // what makes a skipped frame leave the assembler's previous mask alone.
        //
        // While focus is gone the sample is an interruption rather than a poll,
        // for the whole excursion and not only on the frame it began. Publishing
        // one release and then resuming the poll would satisfy the letter of C7
        // and none of its point: the platform layer routes the player's key-up
        // to whatever they alt-tabbed to and never clears its own value, so the
        // very next frame would report that key held again and the viewpoint
        // would walk on. Repeating Interrupt() is also what keeps the resume
        // honest -- it leaves the assembler in its baseline state, so the first
        // sample after focus returns adopts what is genuinely held and emits no
        // press edge (contract C8).
        const Application::InputSnapshot input = inputFocus_.IsFocused()
                                                     ? inputAssembler_.Assemble(SampleDevice())
                                                     : inputAssembler_.Interrupt();
        const auto result = runtime_->Tick(deltaTime, input);
        // Recorded on the transition only, with the same stage name the Unload
        // path uses, so one grep finds every interruption whatever triggered it.
        if (focus == InputFocusTracker::Transition::Lost) {
            Record("Input.Interrupt", "FocusLost", result ? "Success" : "Failure");
        }
        Record("Tick", {}, result ? "Success" : "Failure");
        // Drained every update, not only at shutdown: on Android the process
        // can be killed while backgrounded, and the device validation reads
        // logcat live rather than a file written at exit.
        AppendGameDiagnostics();
        // EngineRuntime never begins shutdown on its own from a Tick failure
        // (FR-026); the host is the only place that decision is made, and it
        // is made on severity: a Recoverable failure is reported and play
        // continues, a Fatal one ends the session.
        if (!result && result.Severity() == Core::RuntimeResultSeverity::Fatal) {
            mSettings.mQuit = true;
        }
    }

    void Draw() override {
        if (!runtime_ || !lifecyclePolicy_.CanDraw()) { return; }
#if JETENGINE_ENABLE_AUTOMATION
        const bool resetRunReady = !automation_.InjectDeviceReset() || runState_.postResetFrameObserved;
        if (automation_.Enabled() && automation_.CaptureTriangle() && resetRunReady &&
            sessionFrames_ >= 1 && !runState_.screenshotRequested) {
            runState_.screenshotRequested = ForgeBackend::RequestForgeScreenshot(*graphics_, "triangle");
        }
#endif

        const auto result = runtime_->RenderFrame();
        Record("RenderFrame", {}, result ? "Success" : "Failure");
        if (!result) {
            // Same severity-driven decision as Update(); EngineRuntime never
            // begins shutdown on its own from a RenderFrame failure either.
            if (result.Severity() == Core::RuntimeResultSeverity::Fatal) { mSettings.mQuit = true; }
            return;
        }
        if (presentationPending_) {
            RecordLifecycle("presentation.first", ReasonName(presentationReason_), "success");
            presentationPending_ = false;
        }
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        if (firstTrianglePresentationMs_ < 0) {
            firstTrianglePresentationMs_ = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - applicationConstructedAt_).count();
        }
#endif
#if JETENGINE_ENABLE_AUTOMATION
        ++runState_.completedFrames;
        ++sessionFrames_;

        if (automation_.InjectDeviceReset() && !runState_.deviceResetInjected && sessionFrames_ >= 1) {
            runState_.deviceResetInjected = true; // Persist before requesting the upstream reset.
            Record("DeviceReset.Requested");
            ResetDesc reset{RESET_TYPE_GPU_MODE_SWITCH};
            requestReset(&reset);
            return;
        }
        if (runState_.deviceResetInjected && lifecyclePolicy_.SessionGeneration() > 1 &&
            sessionFrames_ >= 1) {
            runState_.postResetFrameObserved = true;
        }
        if (automation_.Enabled() && resetRunReady &&
            ((!automation_.CaptureTriangle() && sessionFrames_ >= 3) ||
             (runState_.screenshotRequested && sessionFrames_ >= 3))) {
            mSettings.mQuit = true;
        }
#endif
    }

    const char* GetName() override { return "JetEngineSandbox"; }

private:
    static FoundationReloadKind ToReloadKind(const ReloadDesc* reload) noexcept {
        if (reload && reload->mType != RELOAD_TYPE_ALL && (reload->mType & RELOAD_TYPE_RESIZE)) {
            return FoundationReloadKind::Resize;
        }
        if (reload && reload->mType != RELOAD_TYPE_ALL && (reload->mType & RELOAD_TYPE_RENDERTARGET)) {
            return FoundationReloadKind::RenderTarget;
        }
        return FoundationReloadKind::All;
    }

    // Registers the authored binding table and records how many of its names
    // the foundation actually resolved.
    //
    // The count is recorded rather than merely asserted because an
    // unresolvable name trips an upstream assertion only in a debug build and
    // is otherwise a silent constant zero -- it presents as "that key does
    // nothing" on one platform (research R7). The device legs run release
    // builds and the automation gates parse this report, so a diagnostic
    // reaches further than an assertion ever could. A count below the expected
    // total is recorded as a failure outcome so it is greppable rather than
    // merely present.
    void RegisterInputBindings() {
        const std::size_t resolved = inputSource_.Register();
        char detail[64] = {};
        // NOLINTNEXTLINE(cert-err33-c) -- truncation is impossible for two
        // small integers, and a diagnostic must never fail startup.
        (void)std::snprintf(detail, sizeof(detail), "resolved=%llu;expected=%llu",
                            static_cast<unsigned long long>(resolved),
                            static_cast<unsigned long long>(kForgeInputBindingCount));
        const bool complete = resolved == kForgeInputBindingCount;
        Record("Input.Bindings", detail, complete ? "Success" : "Failure");
        RecordLifecycle("input.bindings", detail, complete ? "success" : "failure");
    }

    // Publishes the interruption sample and re-baselines the assembler.
    //
    // Called from Unload, which is the one place the host learns that the
    // drawable surface is going away -- a resize, a device reset, an Android
    // backgrounding, or a shutdown all arrive here, and all four mean the same
    // thing to input: JetEngine stops observing the player.
    //
    // Contract C7 names three triggers and this callback carries two of them.
    // The third, focus loss, arrives only as a per-frame flag on mSettings and
    // is handled in Update against inputFocus_; it does not come through here,
    // because the foundation schedules no reload for it.
    //
    // The sample is delivered as an ordinary Tick, because a release edge no
    // reader ever sees is not a release. Tick is legal here: it requires only
    // a running session, and this runs before BeginShutdown and before the
    // surface unload. A zero delta time is finite and non-negative, and the
    // frame does no simulation work worth speaking of -- with nothing held,
    // the sample is empty and the sample game performs no world write at all
    // (research R11), which is what keeps the reload gate's payloads
    // byte-identical.
    //
    // Interrupt() is called whether or not the sample can be delivered,
    // because re-baselining is the safety property: an assembler that kept its
    // old mask across a surface loss would fabricate exactly the press
    // FR-014 forbids. In the case where the session cannot tick, no reader
    // exists to observe the gap in the sequence.
    //
    // Exit() deliberately does not do this. It is the end of the session, so
    // there is no later frame in which a release could matter.
    void PublishInputInterruption(const char* reasonName) {
        const Application::InputSnapshot released = inputAssembler_.Interrupt();
        if (!runtime_->CanTick()) {
            Record("Input.Interrupt", reasonName, "Skipped");
            return;
        }
        const auto result = runtime_->Tick(0.0, released);
        Record("Input.Interrupt", reasonName, result ? "Success" : "Failure");
        AppendGameDiagnostics();
    }

    // The device reading this frame publishes.
    //
    // While the automation **capture** option is enabled at runtime, the
    // device is not polled at all and a zeroed reading is published instead.
    // The visual reference gate compares a captured frame, and the sample game
    // now moves its viewpoint when input arrives, so a stray mouse movement
    // across the window during a capture run would change the image and fail
    // the gate with no defect behind it (research R10).
    //
    // Gated on the runtime option, never on the build configuration: an
    // Automation-configuration build that is not capturing keeps exercising
    // the real device path. The sample is still assembled and the sequence
    // still advances, so the commitment and sequence rules stay under test in
    // that configuration too.
    [[nodiscard]] DeviceReading SampleDevice() const noexcept {
#if JETENGINE_ENABLE_AUTOMATION
        if (automation_.Enabled() && automation_.CaptureTriangle()) { return DeviceReading{}; }
#endif
        return inputSource_.Poll();
    }

    static const char* ReasonName(Application::ReloadReason reason) noexcept {
        switch (reason) {
        case Application::ReloadReason::InitialLoad: return "InitialLoad";
        case Application::ReloadReason::Resize: return "Resize";
        case Application::ReloadReason::RenderTargetChange: return "RenderTargetChange";
        case Application::ReloadReason::SurfaceRecreated: return "SurfaceRecreated";
        case Application::ReloadReason::Shutdown: return "Shutdown";
        }
        return "Unknown";
    }

    // The World's current generation, or 0 if none is open. Live-queried, so
    // this is only correct to call while the World reported is still open --
    // capture it into a local before an operation that might close the World
    // (e.g. FinalizeShutdown) rather than querying after the fact.
    [[nodiscard]] std::uint64_t CurrentWorldGeneration() const noexcept {
        return (runtime_ && runtime_->CurrentWorld()) ? runtime_->CurrentWorld()->Generation() : 0;
    }

    void RecordLifecycle(const char* stage, const char* reason, const char* outcome) const {
#if defined(ANDROID) && defined(JETENGINE_DEBUG)
        const std::string safeStage = JsonEscape(stage ? stage : "session.shutdown");
        const std::string safeReason = JsonEscape(reason ? reason : "");
        const std::string safeOutcome = JsonEscape(outcome ? outcome : "failure");
        std::string message = "JetEngineLifecycle {\"schema\":1,\"stage\":\"" + safeStage +
                              "\",\"reason\":\"" + safeReason + "\",\"outcome\":\"" +
                              safeOutcome + "\",\"sessionGeneration\":" +
                              std::to_string(lifecyclePolicy_.SessionGeneration()) +
                              ",\"surfaceGeneration\":" +
                              std::to_string(lifecyclePolicy_.SurfaceGeneration()) +
                              ",\"worldId\":" +
                              std::to_string(lifecyclePolicy_.WorldId()) +
                              ",\"worldGeneration\":" +
                              std::to_string(CurrentWorldGeneration()) + "}";
        RAW_LOGF(eINFO, "%s", message.c_str());
#else
        (void)stage;
        (void)reason;
        (void)outcome;
#endif
    }

    void RecordSessionShutdown(const char* outcome) {
        if (shutdownLifecycleRecorded_) { return; }
        RecordLifecycle("session.shutdown", "Shutdown", outcome);
        shutdownLifecycleRecorded_ = true;
    }

    void Record(const char* stage, const char* reason = "", const char* outcome = "Success") {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        events_.push_back({stage ? stage : "Unknown", reason ? reason : "",
                           outcome ? outcome : "Unknown",
                           lifecyclePolicy_.SessionGeneration(),
                           lifecyclePolicy_.SurfaceGeneration(), lifecyclePolicy_.WorldId(),
                           CurrentWorldGeneration()});
#else
        (void)stage;
        (void)reason;
        (void)outcome;
#endif
    }

    // Explicit-value variant for the world.open/world.close pair. world.open
    // can use the live CurrentWorldGeneration() query (the World still
    // exists); world.close cannot -- by the time shutdown completes the
    // World is already gone -- so its caller captures the identity and
    // generation before calling FinalizeShutdown and passes them here.
    void RecordWorldEvent(const char* stage, std::uint64_t worldId, std::uint64_t worldGeneration) {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        events_.push_back({stage, "", "Success", lifecyclePolicy_.SessionGeneration(),
                           lifecyclePolicy_.SurfaceGeneration(), worldId, worldGeneration});
#endif
#if defined(ANDROID) && defined(JETENGINE_DEBUG)
        const std::string safeStage = JsonEscape(stage);
        std::string message = "JetEngineLifecycle {\"schema\":1,\"stage\":\"" + safeStage +
                              "\",\"reason\":\"\",\"outcome\":\"success\",\"sessionGeneration\":" +
                              std::to_string(lifecyclePolicy_.SessionGeneration()) +
                              ",\"surfaceGeneration\":" +
                              std::to_string(lifecyclePolicy_.SurfaceGeneration()) +
                              ",\"worldId\":" + std::to_string(worldId) +
                              ",\"worldGeneration\":" + std::to_string(worldGeneration) + "}";
        RAW_LOGF(eINFO, "%s", message.c_str());
#else
        (void)stage;
        (void)worldId;
        (void)worldGeneration;
#endif
    }

    void RecordWorldOpen() {
        RecordWorldEvent("world.open", runtime_ ? runtime_->GameWorldId() : 0,
                         CurrentWorldGeneration());
    }

    // Captures the World's identity/generation and records world.close
    // before the caller runs FinalizeShutdown (which closes the World).
    // Idempotent per session, mirroring RecordSessionShutdown. A no-op when
    // no World is currently open (e.g. startup failed before the startup
    // World opened) -- there is nothing to report closing.
    void RecordWorldCloseBeforeShutdown() {
        if (worldCloseLifecycleRecorded_) { return; }
        const std::uint64_t worldId = runtime_ ? runtime_->GameWorldId() : 0;
        if (worldId == 0) { return; }
        RecordWorldEvent("world.close", worldId, CurrentWorldGeneration());
        worldCloseLifecycleRecorded_ = true;
    }

    // Drains the engine recorder's game-authored events into the host's own
    // trace. Two channels exist and only the host's reaches the report file,
    // so without this the game's markers would stay in memory and die with the
    // runtime. Must run while runtime_ is still alive -- Exit() resets it
    // before writing the report. Cursor-based, so calling it repeatedly (once
    // per early-exit path, once at shutdown) never duplicates an event.
    void AppendGameDiagnostics() {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        if (!runtime_) { return; }
        const auto& recorded = runtime_->Diagnostics().Events();
        for (std::size_t index = gameDiagnosticCursor_; index < recorded.size(); ++index) {
            const auto& event = recorded[index];
            if (!event.gameAuthored) { continue; }
            gameDiagnostics_.push_back({event.sequence, event.stage, event.phaseName,
                                        event.sessionGeneration, event.surfaceGeneration,
                                        event.worldGeneration, event.message});
            RecordGameMarkerLog(gameDiagnostics_.back());
        }
        gameDiagnosticCursor_ = recorded.size();
#endif
    }

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    // Device-side emission of one game-authored marker. Deliberately a
    // different log prefix from JetEngineLifecycle: that record has a closed
    // stage/reason/outcome vocabulary the device validator rejects unknown
    // values in, and a game-authored stage is not part of it. Keeping the two
    // apart lets each be validated strictly on its own terms.
    void RecordGameMarkerLog(const GameDiagnosticEvent& event) const {
#if defined(ANDROID) && defined(JETENGINE_DEBUG)
        const std::string line =
            "JetEngineMarker {\"schema\":1,\"stage\":\"" + JsonEscape(event.stage) +
            "\",\"phase\":\"" + JsonEscape(event.phase) +
            "\",\"sessionGeneration\":" + std::to_string(event.sessionGeneration) +
            ",\"surfaceGeneration\":" + std::to_string(event.surfaceGeneration) +
            ",\"worldGeneration\":" + std::to_string(event.worldGeneration) + ",\"message\":\"" +
            JsonEscape(event.message) + "\"}";
        RAW_LOGF(eINFO, "%s", line.c_str());
#else
        (void)event;
#endif
    }
#endif

    void WriteLifecycleReport() const {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        std::filesystem::create_directories("Lifecycle");
        std::ofstream output("Lifecycle/entry-lifecycle.json", std::ios::trunc);
        output << "{\n  \"events\": [\n";
        for (std::size_t index = 0; index < events_.size(); ++index) {
            const auto& event = events_[index];
            output << "    {\"stage\":\"" << JsonEscape(event.stage) << "\"";
            if (!event.reason.empty()) { output << ",\"reason\":\"" << JsonEscape(event.reason) << "\""; }
            output << ",\"outcome\":\"" << event.outcome << "\",\"sessionGeneration\":"
                   << event.sessionGeneration << ",\"surfaceGeneration\":" << event.surfaceGeneration
                   << ",\"worldId\":" << event.worldId
                   << ",\"worldGeneration\":" << event.worldGeneration << '}';
            output << (index + 1 == events_.size() ? "\n" : ",\n");
        }
        // Additive, separate array: the host's own `events` schema is what the
        // 004 reload assertions consume, so game-authored markers get their
        // own section instead of changing the shape of an existing one.
        output << "  ],\n  \"gameDiagnostics\": [\n";
        for (std::size_t index = 0; index < gameDiagnostics_.size(); ++index) {
            const auto& event = gameDiagnostics_[index];
            output << "    {\"sequence\":" << event.sequence << ",\"stage\":\""
                   << JsonEscape(event.stage) << "\",\"phase\":\"" << JsonEscape(event.phase)
                   << "\",\"sessionGeneration\":" << event.sessionGeneration
                   << ",\"surfaceGeneration\":" << event.surfaceGeneration
                   << ",\"worldGeneration\":" << event.worldGeneration << ",\"message\":\""
                   << JsonEscape(event.message) << "\"}";
            output << (index + 1 == gameDiagnostics_.size() ? "\n" : ",\n");
        }
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - applicationConstructedAt_).count();
        output << "  ],\n  \"firstTrianglePresentationMs\": " << firstTrianglePresentationMs_
               << ",\n  \"applicationElapsedMs\": " << elapsed << "\n}\n";
#endif
    }

    LauncherProjectBootstrap bootstrap_{};
#if JETENGINE_ENABLE_AUTOMATION
    AutomationOptions automation_{};
    AutomationRunState runState_{};
#endif
    std::unique_ptr<GraphicsRHI::IGraphicsDevice> graphics_;
    std::unique_ptr<EngineRuntime::EngineRuntime> runtime_;
    FoundationHostLifecyclePolicy lifecyclePolicy_;
    // The input producer, owned by the long-lived host object and therefore
    // surviving the device-reset Exit -> Init cycle, exactly like
    // lifecyclePolicy_ and runState_. That is what makes "the previous mask"
    // mean the previous mask JetEngine published rather than whatever the
    // platform loop last saw. Frame thread only; no synchronization.
    ForgeInputSource inputSource_;
    InputSampleAssembler inputAssembler_;
    // The focus level the previous updated frame saw, retained for the same
    // reason and with the same lifetime as the two above: an excursion has to
    // be recognised once, and the object that recognises it must outlive the
    // device-reset cycle.
    InputFocusTracker inputFocus_;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    std::vector<HostLifecycleEvent> events_;
    std::vector<GameDiagnosticEvent> gameDiagnostics_;
    std::size_t gameDiagnosticCursor_ = 0;
    std::chrono::steady_clock::time_point applicationConstructedAt_;
#endif
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    std::int64_t firstTrianglePresentationMs_ = -1;
#endif
#if JETENGINE_ENABLE_AUTOMATION
    std::uint32_t sessionFrames_ = 0;
#endif
    bool bootstrapInitialized_ = false;
    bool presentationPending_ = false;
    bool shutdownLifecycleRecorded_ = false;
    bool worldCloseLifecycleRecorded_ = false;
    Application::ReloadReason presentationReason_ = Application::ReloadReason::InitialLoad;
};

} // namespace JetEngine::Launcher::Private

DEFINE_APPLICATION_MAIN(JetEngine::Launcher::Private::JetEngineApp)
