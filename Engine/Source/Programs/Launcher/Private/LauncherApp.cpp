#include "AutomationOptions.h"
#include "BuildConfig.h"
#include "CookedByteSourceAdapter.h"
#include "EngineRuntime.h"
#include "FilamentRenderBackend.h"
#include "FrameTimingProbe.h"
#include "IPlatformApplication.h"
#include "IPlatformWindow.h"
#include "LauncherProjectBootstrap.h"
#include "PlatformInput.h"
#include "PlatformLifecyclePolicy.h"
#include "PlatformLog.h"
#include "PlatformPackagedBytes.h"
#include "PlatformWindowDesc.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
#include <filesystem>
#include <fstream>
#include <vector>
#endif

namespace JetEngine::Launcher::Private {
namespace {

constexpr std::size_t kExpectedInputBindings = 1;

bool ReadDiagnosticFlag(const char* desktopEnvName, const char* androidPropertyName) noexcept {
    char value[64]{};
    return Platform::ReadPlatformDiagnosticSetting(
               desktopEnvName, androidPropertyName, value, sizeof(value)) &&
           std::strcmp(value, "1") == 0;
}

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
class InputEffectSink final : public EngineRuntime::IGameDiagnosticSink {
public:
    bool enabled = false;
    void* context = nullptr;
    void (*forward)(void*, const char*, const char*) noexcept = nullptr;

    void Record(const char* stage, const char* message) noexcept override {
        if (enabled) {
            JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Info,
                              "Launcher",
                              "JetEngineInputConsumer %s;stage=%s",
                              message ? message : "",
                              stage ? stage : "");
        }
        if (forward) {
            forward(context, stage, message);
        }
    }
};

void TraceNativeInput(std::uint64_t epoch, const Platform::DeviceInputEvent& event) noexcept {
    JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Info,
                      "Launcher",
                      "JetEngineInputSource nativeEpoch=%llu;nativeSequence=%llu;kind=%u;code=%u;activation=%llu;x=%.3f;y=%.3f",
                      static_cast<unsigned long long>(epoch),
                      static_cast<unsigned long long>(event.sequence),
                      static_cast<unsigned>(event.kind),
                      static_cast<unsigned>(event.button),
                      static_cast<unsigned long long>(event.contactKey),
                      event.x,
                      event.y);
}
#endif

struct HostLifecycleEvent final {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    Core::DiagnosticText<32> stage;
    Core::DiagnosticText<32> reason;
    Core::DiagnosticText<16> outcome{"Success"};
    std::uint64_t sessionGeneration = 0;
    std::uint64_t surfaceGeneration = 0;
    std::uint64_t worldId = 0;
    std::uint64_t worldGeneration = 0;
    bool critical = true;
#endif
};

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
struct GameDiagnosticEvent final {
    std::uint64_t sequence = 0;
    Core::DiagnosticText<48> stage;
    Core::DiagnosticText<24> phase;
    std::uint64_t sessionGeneration = 0;
    std::uint64_t surfaceGeneration = 0;
    std::uint64_t worldGeneration = 0;
    Core::DiagnosticText<512> message;
};
#endif

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
std::string JsonEscape(const std::string& value) {
    std::string result;
    result.reserve(value.size());
    for (char character : value) {
        if (character == '\\' || character == '"') {
            result.push_back('\\');
        }
        if (character == '\n') {
            result += "\\n";
        } else {
            result.push_back(character);
        }
    }
    return result;
}
#endif

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
static_assert(5120 * sizeof(Core::RuntimeDiagnostic) + 1280 * sizeof(HostLifecycleEvent) +
                      448 * sizeof(GameDiagnosticEvent) + 1024 * sizeof(Core::RuntimeDiagnostic) +
                      2 * (256 * 1024 + sizeof(std::size_t)) + 4096 + 2048 <
                  2 * 1024 * 1024,
              "Combined diagnostic retention/export budget exceeded");

class DiagnosticReportBuffer final : public std::streambuf {
public:
    explicit DiagnosticReportBuffer(std::ostream& destination) : destination_(destination) {
        setp(staging_.data(), staging_.data() + staging_.size());
    }
    ~DiagnosticReportBuffer() override { sync(); }
    [[nodiscard]] bool Inconclusive() const noexcept { return queue_.Inconclusive(); }

protected:
    int sync() override {
        const auto bytes = static_cast<std::size_t>(pptr() - pbase());
        if (!bytes) {
            return queue_.Inconclusive() ? -1 : 0;
        }
        const bool queued = queue_.Enqueue(pbase(), bytes);
        setp(staging_.data(), staging_.data() + staging_.size());
        const bool written = queue_.DrainOne(
            [](const char* data, std::size_t size, void* context) {
                auto& stream = *static_cast<std::ostream*>(context);
                stream.write(data, static_cast<std::streamsize>(size));
                stream.flush();
                return static_cast<bool>(stream);
            },
            &destination_);
        return queued && written ? 0 : -1;
    }

    int_type overflow(int_type value) override {
        if (sync() != 0) {
            return traits_type::eof();
        }
        if (!traits_type::eq_int_type(value, traits_type::eof())) {
            *pptr() = traits_type::to_char_type(value);
            pbump(1);
        }
        return traits_type::not_eof(value);
    }

private:
    std::ostream& destination_;
    Core::DiagnosticExportQueue queue_;
    std::array<char, 4096> staging_{};
};
#endif

} // namespace

// L4 Composition Root wiring L1 Platform + L3 FilamentBackend + L4 EngineRuntime.
class LauncherApp final : public Platform::IPlatformAppHooks {
public:
    LauncherApp(int argc, const char* const* argv, Platform::PlatformKind platformKind) noexcept
        : argc_(argc), argv_(argv), lifecyclePolicy_(platformKind) {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        applicationConstructedAt_ = std::chrono::steady_clock::now();
        events_.reserve(1280);
        gameDiagnostics_.reserve(448);
        coreCriticalEvents_.reserve(1024);
#endif
    }

    Core::RuntimeResult OnInitialize(Platform::IPlatformApplication& app) override {
        app_ = &app;
        if (runtime_) {
            if (runtime_->Session() != EngineRuntime::SessionState::Terminated) {
                Record("Initialize.RetainedSession", "Cleanup is incomplete.", "Failure");
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                    "Launcher.Initialize",
                                                    "Previous session cleanup is incomplete.");
            }
            runtime_.reset();
            graphics_.reset();
        }

        if (!bootstrapInitialized_) {
            const auto built = BuildLauncherProjectBootstrap(
                argc_,
                argv_,
                bootstrap_,
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
                ReadDiagnosticFlag("JETENGINE_LEVEL_STREAMING_PROBE", "debug.jetengine.level_probe"),
                ReadDiagnosticFlag("JETENGINE_COMPONENT_PROBE", "debug.jetengine.component_probe"),
                ReadDiagnosticFlag("JETENGINE_MESH_MODEL_PROBE", "debug.jetengine.mesh_model_probe")
#else
                false,
                false,
                false
#endif
            );
            if (!built) {
                Record("Bootstrap.Create", built.Message().c_str(), "Failure");
                return built;
            }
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
        gpuProbeComplete_ = false;
        preparationHoldFrames_ = 0;
        shutdownLifecycleRecorded_ = false;
        worldCloseLifecycleRecorded_ = false;

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        std::filesystem::create_directories("Captures");
        std::filesystem::create_directories("Lifecycle");
#endif

        const bool isAndroid = app.Kind() == Platform::PlatformKind::Android;
        if (!cookedBytes_) {
            Platform::PlatformByteSourceLimits limits{};
            if (isAndroid) {
                limits.maxRequests = 64;
                limits.maxReservedChunkBytes = 4ULL * 1024 * 1024;
                limits.maxCpuAllocationBytes = 96ULL * 1024 * 1024;
            }
            cookedBytes_ = std::make_unique<CookedByteSourceAdapter>(
                Platform::CreatePlatformPackagedByteSource(
                    limits, nullptr, app.NativeAssetContext()));
        }
        const auto restartResult = cookedBytes_->Restart();
        if (!restartResult) {
            Record("Content.Bytes", "restart_failed", "Failure");
            return restartResult;
        }

        // Byte-adapter readiness only: no asset identity/format interpretation
        // occurs in Launcher. Typed content policy belongs to Asset/projects.
        Asset::ByteReadTicket readiness{};
        const auto started = std::chrono::steady_clock::now();
        auto byteResult =
            cookedBytes_->BeginRead({"Cooked/manifest.json", 0, 64, nextSessionGeneration},
                                    readiness);
        Asset::ByteReadCompletion completion{};
        while (byteResult) {
            byteResult = cookedBytes_->Poll(readiness, completion);
            if (!byteResult || completion.state != Asset::ByteReadState::Pending) {
                break;
            }
            if (std::chrono::steady_clock::now() - started > std::chrono::seconds(5)) {
                (void)cookedBytes_->Cancel(readiness);
                cookedBytes_->StopAndJoin();
                break;
            }
            std::this_thread::yield();
        }
        const bool bytesReady = byteResult && completion.state == Asset::ByteReadState::Ready &&
                                completion.bytes.size == 64;
        if (readiness.IsValid()) {
            (void)cookedBytes_->Release(readiness);
        }
        Record("Content.Bytes", bytesReady ? "bytes=64" : "unavailable",
               bytesReady ? "Success" : "Failure");
#if JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        JET_PLATFORM_LOGF(
            Platform::PlatformLogLevel::Info,
            "Launcher",
            "JetEngineCookedBytes status=%s;bytes=%u;microseconds=%llu",
            bytesReady ? "ready" : "failed",
            bytesReady ? 64U : 0U,
            static_cast<unsigned long long>(
                std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::steady_clock::now() - started)
                    .count()));
#endif
        if (!bytesReady) {
            cookedBytes_->StopAndJoin();
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::IoFailure,
                                                "Launcher.ContentBytes",
                                                "Cooked/manifest.json readiness read failed.");
        }

        graphics_ = FilamentBackend::CreateFilamentRenderBackend(nextSessionGeneration, false);
        if (!graphics_) {
            cookedBytes_->StopAndJoin();
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InitializationFailed,
                                                "Launcher.RenderBackend",
                                                "CreateFilamentRenderBackend returned null.");
        }

#if JETENGINE_ENABLE_AUTOMATION
        const auto failureStage =
            automation_.FailureStage() == AutomationFailureStage::Initialize
                ? EngineRuntime::RuntimeFailureStage::Initialize
                : (automation_.FailureStage() == AutomationFailureStage::LoadSurface
                       ? EngineRuntime::RuntimeFailureStage::LoadRenderSurface
                       : EngineRuntime::RuntimeFailureStage::None);
#else
        constexpr auto failureStage = EngineRuntime::RuntimeFailureStage::None;
#endif

        Asset::ProjectContentLimits contentLimits{};
        if (isAndroid) {
            contentLimits.validation.maxPayloadBytes = 16ULL * 1024 * 1024;
            contentLimits.maxCpuBytes = 96ULL * 1024 * 1024 - 4ULL * 1024 * 1024 -
                                        32ULL * 1024 * 1024 - cookedBytes_->Stats().metadataBytes;
        } else {
            contentLimits.maxCpuBytes = 256ULL * 1024 * 1024 - 8ULL * 1024 * 1024 -
                                        88ULL * 1024 * 1024 - cookedBytes_->Stats().metadataBytes;
        }
        const auto reserved = ReserveSourceResources(bootstrap_.SourceResources(), contentLimits);
        if (!reserved) {
            Record("Content.SourceBudget", {}, "Failure");
            CleanupFailedInitialize();
            return reserved;
        }

        if (bootstrap_.applicationSource) {
            runtime_ = std::make_unique<EngineRuntime::EngineRuntime>(
                *graphics_,
                *bootstrap_.applicationSource,
                nextSessionGeneration,
                EngineRuntime::RuntimeFailureInjection{failureStage},
                cookedBytes_.get(),
                bootstrap_.content,
                contentLimits,
                DiagnosticObserver());
        } else {
            runtime_ = std::make_unique<EngineRuntime::EngineRuntime>(
                *graphics_,
                bootstrap_.gameFactory,
                nextSessionGeneration,
                EngineRuntime::RuntimeFailureInjection{failureStage},
                cookedBytes_.get(),
                bootstrap_.content,
                contentLimits,
                DiagnosticObserver());
        }

        auto result = runtime_->Initialize(bootstrap_.launch);
        if (!result) {
            Record("Initialize", {}, "Failure");
            RecordLifecycle("session.init", {}, "failure");
            RecordWorldCloseBeforeShutdown();
            (void)runtime_->FinalizeShutdown();
            AppendGameDiagnostics();
            WriteLifecycleReport();
            CleanupFailedInitialize();
            return result;
        }

        const bool deferred =
            bootstrap_.applicationSource &&
            bootstrap_.applicationSource->BootOptions().policy ==
                EngineRuntime::WorldStartupPolicy::Deferred;
        result = lifecyclePolicy_.CommitSessionInitialized(runtime_->GameWorldId(), deferred);
        if (!result) {
            Record("Initialize", {}, "Failure");
            RecordLifecycle("session.init", {}, "failure");
            RecordWorldCloseBeforeShutdown();
            (void)runtime_->FinalizeShutdown();
            AppendGameDiagnostics();
            WriteLifecycleReport();
            CleanupFailedInitialize();
            return result;
        }

        RecordLifecycle("session.init", {}, "success");
        Record("Initialize");

        if (!ConfigureInputBindings()) {
            OnExit();
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InitializationFailed,
                                                "Launcher.InputBindings",
                                                "Platform native input is unavailable.");
        }
        if (runtime_->GameWorldId() != 0) {
            RecordWorldOpen();
        }
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnLoadSurface(Application::ReloadReason reason,
                                      const Platform::IPlatformWindow& window) override {
        if (!runtime_ || !graphics_) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                "Launcher.LoadSurface",
                                                "Runtime or render backend is unavailable.");
        }
        const char* reasonName = ReasonName(reason);
        RenderBackend::RenderSurfaceDesc surface{};
        surface.width = window.ClientWidth();
        surface.height = window.ClientHeight();
        surface.generation = lifecyclePolicy_.SurfaceGeneration() + 1;
        if (!surface.HasDrawableExtent()) {
            Record("LoadRenderSurface.Skipped", reasonName, "Skipped");
            return Core::RuntimeResult::Success();
        }

        auto result = graphics_->Device().AttachNativeSurface(window.NativeWindowHandle());
        RecordLifecycle("surface.bind", reasonName, result ? "success" : "failure");
        if (!result) {
            Record("BindRenderSurface", reasonName, "Failure");
            return result;
        }

        result = runtime_->LoadRenderSurface(reason, surface);
        if (!result) {
            RecordLifecycle("surface.load", reasonName, "failure");
            Record("LoadRenderSurface", reasonName, "Failure");
            Record("Game.Stop");
            graphics_->Device().DetachNativeSurface();
            RecordLifecycle("surface.clear", reasonName, "success");
            RecordWorldCloseBeforeShutdown();
            const auto finalized = runtime_->FinalizeShutdown();
            RecordSessionShutdown(finalized ? "success" : "failure");
            if (runtime_->Session() == EngineRuntime::SessionState::Terminated) {
                (void)lifecyclePolicy_.CommitFinalExit();
            }
            AppendGameDiagnostics();
            WriteLifecycleReport();
            return result;
        }

        result = lifecyclePolicy_.CommitSurfaceLoaded();
        if (!result) {
            (void)runtime_->UnloadRenderSurface(reason);
            graphics_->Device().DetachNativeSurface();
            RecordLifecycle("surface.load", reasonName, "failure");
            return result;
        }

        presentationReason_ = reason;
        presentationPending_ = true;
        RecordLifecycle("surface.load", reasonName, "success");
        Record("LoadRenderSurface", reasonName);
        return Core::RuntimeResult::Success();
    }

    void OnUnloadSurface(Application::ReloadReason reason) override {
        if (!runtime_ || !graphics_) {
            return;
        }
        const char* reasonName = ReasonName(reason);
        PublishInputInterruption(reasonName);
        presentationPending_ = false;
        if (!lifecyclePolicy_.CanDraw()) {
            RecordLifecycle("surface.unload", reasonName, "skipped");
            graphics_->Device().DetachNativeSurface();
            RecordLifecycle("surface.clear", reasonName, "skipped");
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
        if (!unload) {
            return;
        }
        Record("GraphicsSurface.Unload", reasonName);
        Record("UnloadRenderSurface", reasonName);
        graphics_->Device().DetachNativeSurface();
        RecordLifecycle("surface.clear", reasonName, "success");
    }

    void OnUpdate(float deltaSeconds) override {
        FrameTimingProbe::Scope timing(frameTiming_, false, &ReportFrameTiming,
                                       FrameProfilingEnabled());
        if (!runtime_ || !app_) {
            return;
        }

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        char action[128]{};
        (void)Platform::ReadPlatformDiagnosticSetting(
            "JETENGINE_LIFECYCLE_ACTION",
            "debug.jetengine.lifecycle_action",
            action,
            sizeof(action));
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        char controlPath[512]{};
        if (Platform::ReadPlatformDiagnosticSetting(
                "JETENGINE_LIFECYCLE_CONTROL", nullptr, controlPath, sizeof(controlPath))) {
            std::ifstream file(controlPath);
            if (file) {
                file.getline(action, sizeof(action));
            }
        }
#endif
        if (action[0] != '\0' && std::strcmp(action, lastLifecycleAction_) != 0) {
            (void)std::snprintf(lastLifecycleAction_, sizeof(lastLifecycleAction_), "%s", action);
            if (std::strncmp(action, "world:", 6) == 0) {
                World::WorldDesc desc;
                desc.name = "LifecycleValidationWorld";
                const auto requested = runtime_->RequestOpenWorld(std::move(desc));
                JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Info,
                                  "Launcher",
                                  "JetEngineLifecycleAction action=world;outcome=%s",
                                  requested ? "Success" : "Failure");
            } else if (std::strncmp(action, "surface:", 8) == 0) {
                JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Info,
                                  "Launcher",
                                  "JetEngineLifecycleAction action=surface;outcome=Requested");
                app_->RequestSurfaceReload(Platform::PlatformReloadKind::RenderTarget);
            } else if (std::strncmp(action, "reset:", 6) == 0) {
                JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Info,
                                  "Launcher",
                                  "JetEngineLifecycleAction action=reset;outcome=Requested");
                app_->RequestReset();
            } else if (std::strncmp(action, "quit:", 5) == 0) {
                JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Info,
                                  "Launcher",
                                  "JetEngineLifecycleAction action=quit;outcome=Requested");
                app_->RequestQuit();
#if JETENGINE_ENABLE_AUTOMATION
            } else if (std::strncmp(action, "capture:", 8) == 0) {
                const char* tag = action[8] ? action + 8 : "mesh_model";
                const std::string capturePath = std::string("Captures/JetEngine_") + tag + ".png";
                const bool ok =
                    static_cast<bool>(graphics_->Diagnostics().RequestScreenshot(capturePath.c_str()));
                JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Info,
                                  "Launcher",
                                  "JetEngineLifecycleAction action=capture;tag=%s;outcome=%s",
                                  tag,
                                  ok ? "Success" : "Failure");
#endif
            }
        }

        if (ReadDiagnosticFlag("JETENGINE_LEVEL_LIFECYCLE_PROBE", "debug.jetengine.level_lifecycle") &&
            runtime_->GetStartupStatus().state == EngineRuntime::StartupState::Preparing &&
            preparationHoldFrames_ < 90) {
            if (++preparationHoldFrames_ == 6) {
                JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Info,
                                  "Launcher",
                                  "JetEngineLifecyclePreparing session=%llu;world=%llu;surface=Requested",
                                  static_cast<unsigned long long>(runtime_->SessionGeneration()),
                                  static_cast<unsigned long long>(runtime_->GameWorldId()));
                app_->RequestSurfaceReload(Platform::PlatformReloadKind::RenderTarget);
            }
            if (preparationHoldFrames_ > 1) {
                return;
            }
        }
#endif

        auto reading = SampleDevice();
        if (!lifecyclePolicy_.CanDraw()) {
            inputAssembler_.QueueInterruption();
            return;
        }

        const auto focus = inputFocus_.Observe(app_->Window().IsFocused());
        if (focus == Platform::InputFocusTracker::Transition::Lost) {
            inputAssembler_.QueueInterruption();
        }
        reading.focused = reading.focused && inputFocus_.IsFocused();
        const Application::InputSnapshot input = inputAssembler_.Assemble(reading);
        if (app_->IsInputClosed() || inputAssembler_.IsClosed()) {
            Record("Input.Closed", {}, "Failure");
            app_->RequestQuit();
            return;
        }
        TraceInputFrame("translated", input);

        const auto previousWorld = runtime_->GameWorldId();
        const auto previousGeneration = CurrentWorldGeneration();
        const auto result = runtime_->Tick(deltaSeconds, input);
        if (result && runtime_->GameWorldId() != 0 && runtime_->GameWorldId() != previousWorld) {
            if (previousWorld != 0) {
                RecordWorldEvent("world.close", previousWorld, previousGeneration);
            }
            (void)lifecyclePolicy_.ObserveWorldIdentity(runtime_->GameWorldId());
            worldCloseLifecycleRecorded_ = false;
            RecordWorldOpen();
        }
        if (result) {
            TraceInputFrame("committed", runtime_->CurrentInput());
        }
        if (focus == Platform::InputFocusTracker::Transition::Lost) {
            Record("Input.Interrupt", "FocusLost", result ? "Success" : "Failure");
        }
        Record("Tick", {}, result ? "Success" : "Failure");
        AppendGameDiagnostics();
        if (!result && result.Severity() == Core::RuntimeResultSeverity::Fatal) {
            app_->RequestQuit();
        }
    }

    void OnDraw() override {
        if (!runtime_ || !app_ || !lifecyclePolicy_.CanDraw()) {
            return;
        }
        FrameTimingProbe::Scope timing(frameTiming_, true, &ReportFrameTiming,
                                       FrameProfilingEnabled());

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        if (!gpuProbeComplete_ &&
            ReadDiagnosticFlag("JETENGINE_GPU_PROBE", "debug.jetengine.gpu_probe")) {
            gpuProbeComplete_ = true;
            const auto checked = graphics_->Diagnostics().ValidateResourceLifetime();
            JET_PLATFORM_LOGF(
                Platform::PlatformLogLevel::Info,
                "Launcher",
                "JetEngineGpuLifetimeProbe outcome=%s;epoch=%llu;nativePending=%d;retained=%d;discardResolved=%d",
                checked ? "Success" : "Failure",
                static_cast<unsigned long long>(graphics_->Device().DeviceEpoch()),
                checked ? 1 : 0,
                checked ? 1 : 0,
                checked ? 1 : 0);
            if (!checked) {
                app_->RequestQuit();
                return;
            }
            const auto uploaded = graphics_->Diagnostics().ValidateUploads();
            JET_PLATFORM_LOGF(
                Platform::PlatformLogLevel::Info,
                "Launcher",
                "JetEngineGpuUploadProbe outcome=%s;epoch=%llu;partialPending=%d;finalResident=%d",
                uploaded ? "Success" : "Failure",
                static_cast<unsigned long long>(graphics_->Device().DeviceEpoch()),
                uploaded ? 1 : 0,
                uploaded ? 1 : 0);
            if (!uploaded) {
                app_->RequestQuit();
                return;
            }
        }
#endif

#if JETENGINE_ENABLE_AUTOMATION
        const bool resetRunReady =
            !automation_.InjectDeviceReset() || runState_.postResetFrameObserved;
        if (automation_.Enabled() && automation_.CaptureTriangle() && resetRunReady &&
            sessionFrames_ >= 1 && runtime_->LastRenderedItemCount() > 0 &&
            runtime_->LastRenderedItemCount() == runtime_->LastExtractedItemCount() &&
            !runState_.screenshotRequested) {
            std::error_code removeErr;
            std::filesystem::remove("Captures/JetEngineSandbox_triangle.png", removeErr);
            runState_.screenshotRequested = static_cast<bool>(
                graphics_->Diagnostics().RequestScreenshot("Captures/JetEngineSandbox_triangle.png"));
        }
#endif

        const auto result = runtime_->RenderFrame();
        Record("RenderFrame", {}, result ? "Success" : "Failure");
        if (!result) {
            if (!renderFailureLogged_) {
                renderFailureLogged_ = true;
                JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Error,
                                  "Launcher",
                                  "RenderFrame failed: %s",
                                  result.Message().c_str());
            }
            if (result.Severity() == Core::RuntimeResultSeverity::Fatal) {
                app_->RequestQuit();
            }
            return;
        }
        renderFailureLogged_ = false;
        if (presentationPending_) {
            RecordLifecycle("presentation.first", ReasonName(presentationReason_), "success");
            presentationPending_ = false;
        }

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        if (resourceSample_++ % 120 == 0) {
            RenderBackend::RenderResourceStats gpu{};
            if (graphics_->Diagnostics().QueryResourceStats(gpu)) {
                const auto cpu = runtime_->AssetStats();
                const auto io = cookedBytes_->Stats();
                const auto content = runtime_->ContentResources();
                const auto totalCpu = cpu.allocatedBytes + gpu.cpuUploadCopyBytes +
                                      gpu.cpuMappedStagingBytes + gpu.metadataBytes +
                                      io.metadataBytes + io.reservedBytes +
                                      runtime_->RenderContentMetadataBytes() +
                                      bootstrap_.SourceResources().planBytes;
                JET_PLATFORM_LOGF(
                    Platform::PlatformLogLevel::Info,
                    "Launcher",
                    "JetEngineResources profile=%s;cpuAllocated=%llu;cpuAsset=%llu;cpuIo=%llu;cpuUpload=%llu;gpuAllocated=%llu;gpuResident=%llu;gpuUploading=%llu;gpuRetiring=%llu;gpuPeak=%llu;uploadFrame=%llu;pendingUploads=%u;demands=%u;cacheHits=%llu;cpuAssetPeak=%llu;cpuIoPeak=%llu;cpuUploadPeak=%llu;gpuRetiringPeak=%llu;submitted=%llu;completed=%llu;ioPending=%u;ioPeak=%u;assetPending=%u",
                    bootstrap_.resourceProfileHash,
                    static_cast<unsigned long long>(totalCpu),
                    static_cast<unsigned long long>(cpu.allocatedBytes),
                    static_cast<unsigned long long>(io.reservedBytes),
                    static_cast<unsigned long long>(gpu.cpuUploadCopyBytes),
                    static_cast<unsigned long long>(gpu.allocatedBytes),
                    static_cast<unsigned long long>(gpu.residentBytes),
                    static_cast<unsigned long long>(gpu.uploadingBytes),
                    static_cast<unsigned long long>(gpu.retiringBytes),
                    static_cast<unsigned long long>(gpu.peakAllocatedBytes),
                    static_cast<unsigned long long>(gpu.uploadBytesThisFrame),
                    gpu.pendingUploads,
                    cpu.demands,
                    static_cast<unsigned long long>(cpu.cacheHits),
                    static_cast<unsigned long long>(cpu.peakBytes),
                    static_cast<unsigned long long>(io.peakReservedBytes),
                    static_cast<unsigned long long>(gpu.peakCpuUploadCopyBytes),
                    static_cast<unsigned long long>(gpu.peakRetiringBytes),
                    static_cast<unsigned long long>(gpu.submittedSerial),
                    static_cast<unsigned long long>(gpu.completedSerial),
                    io.outstanding,
                    io.peakOutstanding,
                    cpu.pending);
                JET_PLATFORM_LOGF(
                    Platform::PlatformLogLevel::Info,
                    "Launcher",
                    "JetEngineLevelMemory planCurrent=%llu;planPeak=%llu;planReserved=%llu;nativeRequested=%llu;nativeReserved=%llu;frameworkMetadata=%llu;retainedOwners=%u;heldPackets=%u",
                    static_cast<unsigned long long>(content.memory.planCurrent),
                    static_cast<unsigned long long>(content.memory.planPeak),
                    static_cast<unsigned long long>(content.memory.planReserved),
                    static_cast<unsigned long long>(content.memory.nativeRequested),
                    static_cast<unsigned long long>(content.memory.nativeReserved),
                    static_cast<unsigned long long>(content.memory.frameworkMetadata),
                    content.memory.retainedOwners,
                    content.heldPackets);
            }
        }
#endif

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        if (firstTrianglePresentationMs_ < 0 && runtime_->LastRenderedItemCount() > 0 &&
            runtime_->LastRenderedItemCount() == runtime_->LastExtractedItemCount()) {
            firstTrianglePresentationMs_ =
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - applicationConstructedAt_)
                    .count();
        }
#endif

#if JETENGINE_ENABLE_AUTOMATION
        ++runState_.completedFrames;
        ++sessionFrames_;

        if (automation_.InjectDeviceReset() && !runState_.deviceResetInjected && sessionFrames_ >= 1) {
            runState_.deviceResetInjected = true;
            Record("DeviceReset.Requested");
            app_->RequestReset();
            return;
        }
        if (runState_.deviceResetInjected && lifecyclePolicy_.SessionGeneration() > 1 &&
            sessionFrames_ >= 1) {
            runState_.postResetFrameObserved = true;
        }
        bool screenshotReady = false;
        if (runState_.screenshotRequested) {
            std::error_code existsErr;
            screenshotReady =
                std::filesystem::exists("Captures/JetEngineSandbox_triangle.png", existsErr) &&
                !existsErr;
        }
        if (automation_.Enabled() && resetRunReady &&
            ((!automation_.CaptureTriangle() && sessionFrames_ >= 3) ||
             (screenshotReady && sessionFrames_ >= 3))) {
            app_->RequestQuit();
        }
#endif
    }

    void OnExit() override {
        inputAssembler_.CloseInputEpoch();
        if (runtime_) {
            if (lifecyclePolicy_.CanDraw()) {
                (void)lifecyclePolicy_.BeginSurfaceUnload();
                RecordWorldCloseBeforeShutdown();
                (void)runtime_->BeginShutdown();
                const auto unload =
                    runtime_->UnloadRenderSurface(Application::ReloadReason::Shutdown);
                RecordLifecycle("surface.unload", "Shutdown", unload ? "success" : "failure");
                if (unload && graphics_) {
                    graphics_->Device().DetachNativeSurface();
                    RecordLifecycle("surface.clear", "Shutdown", "success");
                }
            } else {
                RecordLifecycle("surface.unload", "Shutdown", "skipped");
                if (graphics_) {
                    graphics_->Device().DetachNativeSurface();
                }
                RecordLifecycle("surface.clear", "Shutdown", "skipped");
            }
            RecordWorldCloseBeforeShutdown();
            const auto finalized = runtime_->FinalizeShutdown();
            RecordSessionShutdown(finalized ? "success" : "failure");
            Record("FinalizeShutdown");
            AppendGameDiagnostics();
            if (runtime_->Session() != EngineRuntime::SessionState::Terminated) {
                Record("FinalizeShutdown.RetainedSession",
                       "Preserving Runtime, device and worker ownership.",
                       "Failure");
                WriteLifecycleReport();
                return;
            }
            (void)lifecyclePolicy_.CommitFinalExit();
            runtime_.reset();
        }
        if (cookedBytes_) {
            cookedBytes_->StopAndJoin();
        }
        graphics_.reset();
        WriteLifecycleReport();
    }

    void OnInterrupted() noexcept override { inputAssembler_.QueueInterruption(); }

private:
    void CleanupFailedInitialize() {
        if (runtime_) {
            if (runtime_->Session() != EngineRuntime::SessionState::Terminated) {
                return;
            }
            runtime_.reset();
        }
        if (cookedBytes_) {
            cookedBytes_->StopAndJoin();
        }
        graphics_.reset();
    }

    static void ReportFrameTiming(const FrameTimingProbe::Summary& value) {
        JET_PLATFORM_LOGF(
            Platform::PlatformLogLevel::Info,
            "Launcher",
            "JetEngineP2Frame frames=%llu;seconds=%.3f;frameP95_ms=%.3f;frameP99_ms=%.3f;callbackP95_ms=%.3f;callbackP99_ms=%.3f;tail=%llu;gpuTimestamp=Unavailable;binWidth_ms=0.5",
            static_cast<unsigned long long>(value.frames),
            value.seconds,
            value.frame95,
            value.frame99,
            value.work95,
            value.work99,
            static_cast<unsigned long long>(value.tail));
    }

    static bool FrameProfilingEnabled() noexcept {
        return ReadDiagnosticFlag("JETENGINE_P2_PROFILE", "debug.jetengine.p2_profile");
    }

    bool ConfigureInputBindings() {
        const bool complete = app_ != nullptr && !app_->IsInputClosed();
        const std::size_t resolved = complete ? kExpectedInputBindings : 0;
        char detail[64]{};
        (void)std::snprintf(detail,
                            sizeof(detail),
                            "resolved=%llu;expected=%llu",
                            static_cast<unsigned long long>(resolved),
                            static_cast<unsigned long long>(kExpectedInputBindings));
        Record("Input.Bindings", detail, complete ? "Success" : "Failure");
        RecordLifecycle("input.bindings", detail, complete ? "success" : "failure");
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        inputDrop_ = ReadDiagnosticFlag("JETENGINE_INPUT_DROP", "debug.jetengine.input_drop");
        inputTrace_ =
            inputDrop_ || ReadDiagnosticFlag("JETENGINE_INPUT_TRACE", "debug.jetengine.input_trace");
        inputEffectSink_.enabled = inputTrace_;
        if (inputTrace_ && app_ != nullptr) {
            app_->SetInputTrace(&TraceNativeInput);
            JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Info,
                              "Launcher",
                              "JetEngineInputReady resolved=%llu;drop=%u",
                              static_cast<unsigned long long>(resolved),
                              inputDrop_ ? 1U : 0U);
        }
#endif
        return complete;
    }

    EngineRuntime::IGameDiagnosticSink* DiagnosticObserver() noexcept {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        inputEffectSink_.enabled =
            ReadDiagnosticFlag("JETENGINE_LEVEL_STREAMING_PROBE", "debug.jetengine.level_probe") ||
            ReadDiagnosticFlag("JETENGINE_INPUT_TRACE", "debug.jetengine.input_trace") ||
            ReadDiagnosticFlag("JETENGINE_INPUT_DROP", "debug.jetengine.input_drop");
        inputEffectSink_.context = this;
        inputEffectSink_.forward = [](void* owner, const char* stage, const char* message) noexcept {
            static_cast<LauncherApp*>(owner)->ForwardGameDiagnostic(stage, message);
        };
        return &inputEffectSink_;
#else
        return nullptr;
#endif
    }

    void ForwardGameDiagnostic(const char* stage, const char* message) noexcept {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        Core::DiagnosticText<48> boundedStage;
        Core::DiagnosticText<512> boundedMessage;
        const bool stageLost = boundedStage.Assign(stage);
        const bool messageLost = boundedMessage.Assign(message);
        if (stageLost || messageLost) {
            diagnosticEvidenceLost_ = true;
        }
        if (gameDiagnostics_.size() == 448) {
            gameDiagnostics_.erase(gameDiagnostics_.begin());
            if (hostOrdinaryDropped_ != UINT64_MAX) {
                ++hostOrdinaryDropped_;
            }
        }
        if (gameObserverSequence_ != UINT64_MAX) {
            ++gameObserverSequence_;
        }
        gameDiagnostics_.push_back({gameObserverSequence_,
                                    boundedStage,
                                    "",
                                    runtime_ ? runtime_->SessionGeneration() : 0,
                                    lifecyclePolicy_.SurfaceGeneration(),
                                    CurrentWorldGeneration(),
                                    boundedMessage});
#endif
#if JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        const std::string line =
            "JetEngineGameDiagnostic {\"schema\":1,\"stage\":\"" +
            JsonEscape(stage ? stage : "") + "\",\"phase\":\"\",\"sessionGeneration\":" +
            std::to_string(runtime_ ? runtime_->SessionGeneration() : 0) +
            ",\"surfaceGeneration\":" +
            std::to_string(runtime_ ? runtime_->SurfaceGeneration() : 0) +
            ",\"worldGeneration\":" + std::to_string(CurrentWorldGeneration()) +
            ",\"message\":\"" + JsonEscape(message ? message : "") + "\"}";
        JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Info, "Launcher", "%s", line.c_str());
#else
        (void)stage;
        (void)message;
#endif
    }

    void TraceInputFrame(const char* phase, const Application::InputSnapshot& input) const {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        if (inputTrace_ && (lastDrainedEvents_ > 0 || input.discontinuity)) {
            JET_PLATFORM_LOGF(
                Platform::PlatformLogLevel::Info,
                "Launcher",
                "JetEngineInputFrame phase=%s;sample=%llu;epoch=%llu;events=%u;sourceLast=%llu;drained=%llu;drop=%u;down=%llu;pressed=%llu;released=%llu",
                phase,
                static_cast<unsigned long long>(input.sampleSequence),
                static_cast<unsigned long long>(input.inputEpoch),
                input.events.count,
                static_cast<unsigned long long>(app_ ? app_->LastNativeInputSequence() : 0),
                static_cast<unsigned long long>(lastDrainedEvents_),
                inputDrop_ ? 1U : 0U,
                static_cast<unsigned long long>(input.down),
                static_cast<unsigned long long>(input.pressed),
                static_cast<unsigned long long>(input.released));
        }
#else
        (void)phase;
        (void)input;
#endif
    }

    void PublishInputInterruption(const char* reasonName) {
        inputAssembler_.QueueInterruption();
        if (app_ != nullptr) {
            app_->QueueInputRebaseline();
        }
        Record("Input.Interrupt", reasonName, "Success");
    }

    [[nodiscard]] Platform::DeviceEventBatch SampleDevice() noexcept {
        Platform::DeviceEventBatch reading =
            app_ != nullptr ? app_->PollInput() : Platform::DeviceEventBatch{};
        lastDrainedEvents_ = reading.count;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        if (inputDrop_) {
            reading.count = 0;
            reading.baselineHeld = 0;
            reading.baselineContactCount = 0;
            reading.baselinePointerPresent = false;
        }
#endif
#if JETENGINE_ENABLE_AUTOMATION
        if (automation_.Enabled() && automation_.CaptureTriangle()) {
            reading.count = 0;
            reading.focused = false;
            reading.baselineTrustworthy = false;
        }
#endif
        return reading;
    }

    static const char* ReasonName(Application::ReloadReason reason) noexcept {
        switch (reason) {
        case Application::ReloadReason::InitialLoad:
            return "InitialLoad";
        case Application::ReloadReason::Resize:
            return "Resize";
        case Application::ReloadReason::RenderTargetChange:
            return "RenderTargetChange";
        case Application::ReloadReason::SurfaceRecreated:
            return "SurfaceRecreated";
        case Application::ReloadReason::Shutdown:
            return "Shutdown";
        }
        return "Unknown";
    }

    [[nodiscard]] std::uint64_t CurrentWorldGeneration() const noexcept {
        return (runtime_ && runtime_->CurrentWorld()) ? runtime_->CurrentWorld()->Generation() : 0;
    }

    void RecordLifecycle(const char* stage, const char* reason, const char* outcome) const {
#if JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS || JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        const std::string safeStage = JsonEscape(stage ? stage : "session.shutdown");
        const std::string safeReason = JsonEscape(reason ? reason : "");
        const std::string safeOutcome = JsonEscape(outcome ? outcome : "failure");
        const std::string message =
            "JetEngineLifecycle {\"schema\":1,\"stage\":\"" + safeStage + "\",\"reason\":\"" +
            safeReason + "\",\"outcome\":\"" + safeOutcome + "\",\"sessionGeneration\":" +
            std::to_string(lifecyclePolicy_.SessionGeneration()) + ",\"surfaceGeneration\":" +
            std::to_string(lifecyclePolicy_.SurfaceGeneration()) + ",\"worldId\":" +
            std::to_string(lifecyclePolicy_.WorldId()) + ",\"worldGeneration\":" +
            std::to_string(CurrentWorldGeneration()) + "}";
        JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Info, "Launcher", "%s", message.c_str());
#else
        (void)stage;
        (void)reason;
        (void)outcome;
#endif
    }

    void RecordSessionShutdown(const char* outcome) {
        if (shutdownLifecycleRecorded_) {
            return;
        }
        RecordLifecycle("session.shutdown", "Shutdown", outcome);
        shutdownLifecycleRecorded_ = true;
    }

    void Record(const char* stage, const char* reason = "", const char* outcome = "Success") {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        const bool critical = !stage ||
                              (std::strcmp(stage, "Tick") != 0 &&
                               std::strcmp(stage, "RenderFrame") != 0) ||
                              !outcome || std::strcmp(outcome, "Success") != 0;
        if (critical && hostCriticalCount_ == 1024) {
            if (hostCriticalDropped_ != UINT64_MAX) {
                ++hostCriticalDropped_;
            }
            return;
        }
        if (!critical && hostOrdinaryCount_ == 256) {
            const auto oldest = std::find_if(
                events_.begin(), events_.end(), [](const auto& value) { return !value.critical; });
            events_.erase(oldest);
            --hostOrdinaryCount_;
            if (hostOrdinaryDropped_ != UINT64_MAX) {
                ++hostOrdinaryDropped_;
            }
        }
        events_.push_back({stage ? stage : "Unknown",
                           reason ? reason : "",
                           outcome ? outcome : "Unknown",
                           lifecyclePolicy_.SessionGeneration(),
                           lifecyclePolicy_.SurfaceGeneration(),
                           lifecyclePolicy_.WorldId(),
                           CurrentWorldGeneration(),
                           critical});
        if (critical) {
            ++hostCriticalCount_;
        } else {
            ++hostOrdinaryCount_;
        }
#else
        (void)stage;
        (void)reason;
        (void)outcome;
#endif
    }

    void RecordWorldEvent(const char* stage, std::uint64_t worldId, std::uint64_t worldGeneration) {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        if (hostCriticalCount_ < 1024) {
            events_.push_back({stage,
                               "",
                               "Success",
                               lifecyclePolicy_.SessionGeneration(),
                               lifecyclePolicy_.SurfaceGeneration(),
                               worldId,
                               worldGeneration});
            ++hostCriticalCount_;
        } else if (hostCriticalDropped_ != UINT64_MAX) {
            ++hostCriticalDropped_;
        }
#endif
#if JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        const std::string safeStage = JsonEscape(stage ? stage : "");
        const std::string message =
            "JetEngineLifecycle {\"schema\":1,\"stage\":\"" + safeStage +
            "\",\"reason\":\"\",\"outcome\":\"success\",\"sessionGeneration\":" +
            std::to_string(lifecyclePolicy_.SessionGeneration()) + ",\"surfaceGeneration\":" +
            std::to_string(lifecyclePolicy_.SurfaceGeneration()) + ",\"worldId\":" +
            std::to_string(worldId) + ",\"worldGeneration\":" + std::to_string(worldGeneration) +
            "}";
        JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Info, "Launcher", "%s", message.c_str());
#else
        (void)stage;
        (void)worldId;
        (void)worldGeneration;
#endif
    }

    void RecordWorldOpen() {
        RecordWorldEvent("world.open",
                         runtime_ ? runtime_->GameWorldId() : 0,
                         CurrentWorldGeneration());
    }

    void RecordWorldCloseBeforeShutdown() {
        if (worldCloseLifecycleRecorded_) {
            return;
        }
        const std::uint64_t worldId = runtime_ ? runtime_->GameWorldId() : 0;
        if (worldId == 0) {
            return;
        }
        RecordWorldEvent("world.close", worldId, CurrentWorldGeneration());
        worldCloseLifecycleRecorded_ = true;
    }

    void AppendGameDiagnostics() {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        if (!runtime_) {
            return;
        }
        const auto& recorder = runtime_->Diagnostics();
        const auto& recorded = recorder.Events();
        const auto session = runtime_->SessionGeneration();
        if (diagnosticCursorSession_ != session) {
            gameDiagnosticCursor_ = 0;
            diagnosticCursorSession_ = session;
        }
        const auto& retention = recorder.Retention();
        if (retention.Inconclusive()) {
            diagnosticEvidenceLost_ = true;
        }
        if (retentionSession_ != session) {
            lastCoreRetention_ = {};
            retentionSession_ = session;
        }
        const auto add = [](std::uint64_t& total, std::uint64_t current, std::uint64_t previous) {
            const auto delta = current >= previous ? current - previous : current;
            total = delta > UINT64_MAX - total ? UINT64_MAX : total + delta;
        };
        add(coreRetention_.ordinaryAccepted, retention.ordinaryAccepted,
            lastCoreRetention_.ordinaryAccepted);
        add(coreRetention_.criticalAccepted, retention.criticalAccepted,
            lastCoreRetention_.criticalAccepted);
        add(coreRetention_.ordinaryDropped, retention.ordinaryDropped,
            lastCoreRetention_.ordinaryDropped);
        add(coreRetention_.criticalDropped, retention.criticalDropped,
            lastCoreRetention_.criticalDropped);
        add(coreRetention_.truncated, retention.truncated, lastCoreRetention_.truncated);
        add(coreRetention_.criticalTruncated, retention.criticalTruncated,
            lastCoreRetention_.criticalTruncated);
        lastCoreRetention_ = retention;
        for (const auto& event : recorded) {
            if (!event.critical || event.sequence <= gameDiagnosticCursor_) {
                continue;
            }
            gameDiagnosticCursor_ = event.sequence;
            if (coreCriticalEvents_.size() == 1024) {
                diagnosticEvidenceLost_ = true;
                if (hostCriticalDropped_ != UINT64_MAX) {
                    ++hostCriticalDropped_;
                }
                continue;
            }
            coreCriticalEvents_.push_back(event);
        }
#endif
    }

    void WriteLifecycleReport() const {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        std::filesystem::create_directories("Lifecycle");
        std::ofstream file("Lifecycle/entry-lifecycle.json.pending", std::ios::trunc);
        DiagnosticReportBuffer exportBuffer(file);
        std::ostream output(&exportBuffer);
        const bool lost = diagnosticEvidenceLost_ || hostCriticalDropped_ != 0;
        output << "{\n  \"diagnosticsInconclusive\": " << (lost ? "true" : "false")
               << ",\n  \"ordinaryDropped\": " << hostOrdinaryDropped_
               << ",\n  \"criticalDropped\": " << hostCriticalDropped_ << ",\n";
        output << "  \"coreRetention\": {\"ordinaryAccepted\":" << coreRetention_.ordinaryAccepted
               << ",\"criticalAccepted\":" << coreRetention_.criticalAccepted
               << ",\"ordinaryDropped\":" << coreRetention_.ordinaryDropped
               << ",\"criticalDropped\":" << coreRetention_.criticalDropped
               << ",\"truncated\":" << coreRetention_.truncated
               << ",\"criticalTruncated\":" << coreRetention_.criticalTruncated << "},\n";
        output << "  \"events\": [\n";
        for (std::size_t index = 0; index < events_.size(); ++index) {
            const auto& event = events_[index];
            output << "    {\"stage\":\"" << JsonEscape(event.stage) << "\"";
            if (!event.reason.empty()) {
                output << ",\"reason\":\"" << JsonEscape(event.reason) << "\"";
            }
            output << ",\"outcome\":\"" << event.outcome.c_str() << "\",\"sessionGeneration\":"
                   << event.sessionGeneration << ",\"surfaceGeneration\":" << event.surfaceGeneration
                   << ",\"worldId\":" << event.worldId
                   << ",\"worldGeneration\":" << event.worldGeneration << '}';
            output << (index + 1 == events_.size() ? "\n" : ",\n");
        }
        output << "  ],\n  \"coreCritical\": [\n";
        for (std::size_t index = 0; index < coreCriticalEvents_.size(); ++index) {
            const auto& event = coreCriticalEvents_[index];
            output << "    {\"sequence\":" << event.sequence << ",\"stage\":\""
                   << JsonEscape(event.stage) << "\",\"phase\":\"" << JsonEscape(event.phaseName)
                   << "\",\"outcome\":" << static_cast<int>(event.outcome)
                   << ",\"sessionGeneration\":" << event.sessionGeneration
                   << ",\"surfaceGeneration\":" << event.surfaceGeneration
                   << ",\"worldGeneration\":" << event.worldGeneration << ",\"message\":\""
                   << JsonEscape(event.message) << "\"}";
            output << (index + 1 == coreCriticalEvents_.size() ? "\n" : ",\n");
        }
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
                                 std::chrono::steady_clock::now() - applicationConstructedAt_)
                                 .count();
        output << "  ],\n  \"firstTrianglePresentationMs\": " << firstTrianglePresentationMs_
               << ",\n  \"applicationElapsedMs\": " << elapsed << "\n}\n";
        output.flush();
        file.close();
        if (!output || !file || exportBuffer.Inconclusive()) {
            JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Error,
                              "Launcher",
                              "JetEngine diagnostics export Inconclusive: sink failure/backpressure.");
            return;
        }
        std::error_code commitError;
        std::filesystem::rename("Lifecycle/entry-lifecycle.json.pending",
                                "Lifecycle/entry-lifecycle.json",
                                commitError);
        if (commitError) {
            JET_PLATFORM_LOGF(Platform::PlatformLogLevel::Error,
                              "Launcher",
                              "JetEngine diagnostics export Inconclusive: commit failure.");
        }
#endif
    }

    int argc_ = 0;
    const char* const* argv_ = nullptr;
    Platform::IPlatformApplication* app_ = nullptr;
    LauncherProjectBootstrap bootstrap_{};
#if JETENGINE_ENABLE_AUTOMATION
    AutomationOptions automation_{};
    AutomationRunState runState_{};
#endif
    std::unique_ptr<RenderBackend::IRenderBackend> graphics_;
    Core::Owned<CookedByteSourceAdapter> cookedBytes_;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
    InputEffectSink inputEffectSink_;
#endif
    std::unique_ptr<EngineRuntime::EngineRuntime> runtime_;
    std::size_t lastDrainedEvents_ = 0;
    bool inputTrace_ = false;
    bool inputDrop_ = false;
    bool gpuProbeComplete_ = false;
    unsigned preparationHoldFrames_ = 0;
    std::uint64_t resourceSample_ = 0;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
    char lastLifecycleAction_[128]{};
#endif
    FrameTimingProbe frameTiming_;
    Platform::PlatformLifecyclePolicy lifecyclePolicy_;
    Platform::InputSampleAssembler inputAssembler_;
    Platform::InputFocusTracker inputFocus_;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    std::vector<HostLifecycleEvent> events_;
    std::vector<GameDiagnosticEvent> gameDiagnostics_;
    std::vector<Core::RuntimeDiagnostic> coreCriticalEvents_;
    std::uint64_t gameDiagnosticCursor_ = 0;
    std::uint64_t diagnosticCursorSession_ = 0;
    std::uint64_t gameObserverSequence_ = 0;
    std::uint64_t hostOrdinaryDropped_ = 0;
    std::uint64_t hostCriticalDropped_ = 0;
    std::size_t hostOrdinaryCount_ = 0;
    std::size_t hostCriticalCount_ = 0;
    Core::DiagnosticRetentionStats coreRetention_{};
    Core::DiagnosticRetentionStats lastCoreRetention_{};
    std::uint64_t retentionSession_ = 0;
    bool diagnosticEvidenceLost_ = false;
    std::chrono::steady_clock::time_point applicationConstructedAt_;
    std::int64_t firstTrianglePresentationMs_ = -1;
#endif
#if JETENGINE_ENABLE_AUTOMATION
    std::uint32_t sessionFrames_ = 0;
#endif
    bool bootstrapInitialized_ = false;
    bool presentationPending_ = false;
    bool renderFailureLogged_ = false;
    bool shutdownLifecycleRecorded_ = false;
    bool worldCloseLifecycleRecorded_ = false;
    Application::ReloadReason presentationReason_ = Application::ReloadReason::InitialLoad;
};

} // namespace JetEngine::Launcher::Private

#if defined(__ANDROID__) || defined(ANDROID)
namespace JetEngine::Platform {

Core::Owned<IPlatformAppHooks> CreateLauncherPlatformHooks() {
    return std::make_unique<JetEngine::Launcher::Private::LauncherApp>(
        0, nullptr, PlatformKind::Android);
}

} // namespace JetEngine::Platform
#else
int main(int argc, char** argv) {
    JetEngine::Platform::PlatformWindowDesc windowDesc{};
    windowDesc.title = "JetEngine";
    windowDesc.clientWidth = 1280;
    windowDesc.clientHeight = 720;
    windowDesc.resizable = true;
    windowDesc.startFullscreen = false;

    auto platformApp = JetEngine::Platform::CreateWin32Application(windowDesc);
    if (!platformApp) {
        return 1;
    }
    JetEngine::Launcher::Private::LauncherApp hooks(
        argc, argv, JetEngine::Platform::PlatformKind::Windows);
    return platformApp->Run(hooks);
}
#endif
