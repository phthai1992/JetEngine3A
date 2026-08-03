#include "BuildConfig.h"
#if JETENGINE_ENABLE_AUTOMATION
#include "AutomationOptions.h"
#endif
#include "LauncherProjectBootstrap.h"

#include "EngineRuntime.h"
#include "ForgeGraphicsDevice.h"

#include "Common_3/Application/Interfaces/IApp.h"
#include "Common_3/OS/Interfaces/IOperatingSystem.h"
#include "Common_3/Utilities/Interfaces/IFileSystem.h"

#include <cstdint>
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
#include <chrono>
#include <filesystem>
#include <fstream>
#endif
#include <memory>
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
#include <string>
#include <utility>
#include <vector>
#endif

namespace JetEngine::Launcher::Private {
namespace {

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
struct HostLifecycleEvent final {
    std::string stage;
    std::string reason;
    std::string outcome{"Success"};
    std::uint64_t sessionGeneration = 0;
    std::uint64_t surfaceGeneration = 0;
    std::uint64_t worldId = 0;
};

std::string JsonEscape(const std::string& value) {
    std::string result;
    for (char character : value) {
        if (character == '\\' || character == '"') { result.push_back('\\'); }
        if (character == '\n') { result += "\\n"; } else { result.push_back(character); }
    }
    return result;
}
#endif

} // namespace

class JetEngineApp final : public IApp {
public:
    JetEngineApp() noexcept {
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
        ++sessionGeneration_;
#if JETENGINE_ENABLE_AUTOMATION
        sessionFrames_ = 0;
#endif
        hasLoadedSurfaceThisSession_ = false;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        currentWorldId_ = 0;
        std::filesystem::create_directories("Captures");
        std::filesystem::create_directories("Lifecycle");
#endif
        fsSetPathForResourceDir(pSystemFileIO, RD_SCREENSHOTS, "Captures/");

        const auto window = reinterpret_cast<std::uintptr_t>(pWindow->handle.window);
        graphics_ = ForgeBackend::CreateForgeGraphicsDevice(window);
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
                                                                  sessionGeneration_,
                                                                  EngineRuntime::RuntimeFailureInjection{failureStage});
        auto result = runtime_->Initialize(bootstrap_.launch);
        if (!result) {
            Record("Initialize", {}, "Failure");
            (void)runtime_->FinalizeShutdown();
            WriteLifecycleReport();
            return false;
        }
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        currentWorldId_ = runtime_->GameWorldId();
#endif
        Record("Initialize");
        return true;
    }

    void Exit() override {
        if (runtime_) {
            (void)runtime_->FinalizeShutdown();
            Record("FinalizeShutdown");
            runtime_.reset();
        }
        graphics_.reset();
        WriteLifecycleReport();
    }

    bool Load(ReloadDesc* reload) override {
        if (!runtime_) { return false; }
        const auto reason = hasLoadedSurfaceThisSession_ ? ToReloadReason(reload)
                                                        : Application::ReloadReason::InitialLoad;
        GraphicsRHI::RenderSurfaceDesc surface{};
        surface.width = static_cast<std::uint32_t>(mSettings.mWidth > 0 ? mSettings.mWidth : 0);
        surface.height = static_cast<std::uint32_t>(mSettings.mHeight > 0 ? mSettings.mHeight : 0);
        surface.generation = ++surfaceGeneration_;
        auto result = runtime_->LoadRenderSurface(reason, surface);
        if (!result) {
            Record("LoadRenderSurface", ReasonName(reason), "Failure");
            Record("Game.Stop");
            (void)runtime_->FinalizeShutdown();
            WriteLifecycleReport();
            return false;
        }
        hasLoadedSurfaceThisSession_ = true;
        Record("LoadRenderSurface", ReasonName(reason));
        return true;
    }

    void Unload(ReloadDesc* reload) override {
        if (!runtime_) { return; }
        const auto reason = ToUnloadReason(reload);
        if (reason == Application::ReloadReason::Shutdown) {
            (void)runtime_->BeginShutdown();
            Record("Game.Stop");
            Record("BeginShutdown");
        }
        (void)runtime_->UnloadRenderSurface(reason);
        Record("GraphicsSurface.Unload", ReasonName(reason));
        Record("UnloadRenderSurface", ReasonName(reason));
    }

    void Update(float deltaTime) override {
        if (!runtime_) { return; }
        Application::InputSnapshot input{};
#if JETENGINE_ENABLE_AUTOMATION
        input.sampleSequence = runState_.completedFrames;
#endif
        const auto result = runtime_->Tick(deltaTime, input);
        Record("Tick", {}, result ? "Success" : "Failure");
        if (!result) { mSettings.mQuit = true; }
    }

    void Draw() override {
        if (!runtime_) { return; }
#if JETENGINE_ENABLE_AUTOMATION
        const bool resetRunReady = !automation_.InjectDeviceReset() || runState_.postResetFrameObserved;
        if (automation_.Enabled() && automation_.CaptureTriangle() && resetRunReady &&
            sessionFrames_ >= 1 && !runState_.screenshotRequested) {
            runState_.screenshotRequested = ForgeBackend::RequestForgeScreenshot(*graphics_, "triangle");
        }
#endif

        const auto result = runtime_->RenderFrame();
        Record("RenderFrame", {}, result ? "Success" : "Failure");
        if (!result) { mSettings.mQuit = true; return; }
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
        if (runState_.deviceResetInjected && sessionGeneration_ > 1 && sessionFrames_ >= 1) {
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
    Application::ReloadReason ToReloadReason(const ReloadDesc* reload) const noexcept {
        if (reload && (reload->mType & RELOAD_TYPE_RESIZE)) { return Application::ReloadReason::Resize; }
        if (reload && (reload->mType & RELOAD_TYPE_RENDERTARGET)) { return Application::ReloadReason::RenderTargetChange; }
        return Application::ReloadReason::InitialLoad;
    }

    Application::ReloadReason ToUnloadReason(const ReloadDesc* reload) const noexcept {
        if (reload && reload->mType != RELOAD_TYPE_ALL && (reload->mType & RELOAD_TYPE_RESIZE)) {
            return Application::ReloadReason::Resize;
        }
        if (reload && reload->mType != RELOAD_TYPE_ALL && (reload->mType & RELOAD_TYPE_RENDERTARGET)) {
            return Application::ReloadReason::RenderTargetChange;
        }
        return Application::ReloadReason::Shutdown;
    }

    static const char* ReasonName(Application::ReloadReason reason) noexcept {
        switch (reason) {
        case Application::ReloadReason::InitialLoad: return "InitialLoad";
        case Application::ReloadReason::Resize: return "Resize";
        case Application::ReloadReason::RenderTargetChange: return "RenderTargetChange";
        case Application::ReloadReason::Shutdown: return "Shutdown";
        }
        return "Unknown";
    }

    void Record(const char* stage, const char* reason = "", const char* outcome = "Success") {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        events_.push_back({stage ? stage : "Unknown", reason ? reason : "",
                           outcome ? outcome : "Unknown",
                           sessionGeneration_, surfaceGeneration_, currentWorldId_});
#else
        (void)stage;
        (void)reason;
        (void)outcome;
#endif
    }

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
                   << ",\"worldId\":" << event.worldId << '}';
            output << (index + 1 == events_.size() ? "\n" : ",\n");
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
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    std::vector<HostLifecycleEvent> events_;
    std::chrono::steady_clock::time_point applicationConstructedAt_;
#endif
    std::uint64_t sessionGeneration_ = 0;
    std::uint64_t surfaceGeneration_ = 0;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    std::uint64_t currentWorldId_ = 0;
    std::int64_t firstTrianglePresentationMs_ = -1;
#endif
#if JETENGINE_ENABLE_AUTOMATION
    std::uint32_t sessionFrames_ = 0;
#endif
    bool bootstrapInitialized_ = false;
    bool hasLoadedSurfaceThisSession_ = false;
};

} // namespace JetEngine::Launcher::Private

DEFINE_APPLICATION_MAIN(JetEngine::Launcher::Private::JetEngineApp)
