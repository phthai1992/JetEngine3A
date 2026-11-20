#include "BuildConfig.h"
#include "FrameTimingProbe.h"
#include "CookedContentByteSource.h"
#if JETENGINE_ENABLE_AUTOMATION
#include "AutomationOptions.h"
#endif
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
#include "NativeInputAdapter.h"

#include <cstdint>
#include <algorithm>
#include <chrono>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#if defined(ANDROID)
#include <sys/system_properties.h>
#endif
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
#if defined(ANDROID)
// Borrowed only while RUN_APPLICATION_MAIN owns the native-app glue loop.
static android_app* nativeApp = nullptr;
#endif
namespace {

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
class InputEffectSink final : public EngineRuntime::IGameDiagnosticSink {
public:
    bool enabled=false;
    void* context=nullptr;
    void(*forward)(void*,const char*,const char*) noexcept=nullptr;
    void Record(const char* stage,const char* message) noexcept override {
        if(enabled)RAW_LOGF(eINFO,"JetEngineInputConsumer %s;stage=%s\n",message ? message : "",stage ? stage : "");
        if(forward)forward(context,stage,message);
    }
};
void TraceNativeInput(std::uint64_t epoch,const DeviceInputEvent& event){
    RAW_LOGF(eINFO,"JetEngineInputSource nativeEpoch=%llu;nativeSequence=%llu;kind=%u;code=%u;activation=%llu;x=%.3f;y=%.3f\n",
        static_cast<unsigned long long>(epoch),static_cast<unsigned long long>(event.sequence),
        static_cast<unsigned>(event.kind),static_cast<unsigned>(event.button),
        static_cast<unsigned long long>(event.contactKey),event.x,event.y);
}
bool InputDiagnosticFlag(const char* desktopName,const char* androidName){
#if JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
    (void)desktopName;char value[PROP_VALUE_MAX]={};
    return __system_property_get(androidName,value)>0 && std::strcmp(value,"1")==0;
#else
    (void)androidName;const char* value=std::getenv(desktopName);
    return value && std::strcmp(value,"1")==0;
#endif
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
    bool critical=true;
#endif
};

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
// A game-authored diagnostic, forwarded verbatim from the engine's recorder.
// The host cannot produce these itself: an entity identity belongs to the game
// that created it, so the payload is opaque here and is only carried through
// to the trace for the integration scripts to assert on.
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

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
static_assert(5120*sizeof(Core::RuntimeDiagnostic)+1280*sizeof(HostLifecycleEvent)+448*sizeof(GameDiagnosticEvent)+
    1024*sizeof(Core::RuntimeDiagnostic)+2*(256*1024+sizeof(std::size_t))+4096+2048<2*1024*1024,"Combined diagnostic retention/export budget exceeded");
#endif

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
// Export runs outside collection. Core never owns a filesystem stream.
class DiagnosticReportBuffer final : public std::streambuf {
public:
    explicit DiagnosticReportBuffer(std::ostream& destination):destination_(destination){setp(staging_.data(),staging_.data()+staging_.size());}
    ~DiagnosticReportBuffer(){sync();}
    bool Inconclusive()const noexcept{return queue_.Inconclusive();}
protected:
    int sync()override {
        const auto bytes=static_cast<std::size_t>(pptr()-pbase());
        if(!bytes)return queue_.Inconclusive()?-1:0;
        const bool queued=queue_.Enqueue(pbase(),bytes);
        setp(staging_.data(),staging_.data()+staging_.size());
        const bool written=queue_.DrainOne([](const char* data,std::size_t size,void* context){
            auto& stream=*static_cast<std::ostream*>(context);stream.write(data,static_cast<std::streamsize>(size));stream.flush();return static_cast<bool>(stream);
        },&destination_);
        return queued&&written?0:-1;
    }
    int_type overflow(int_type value)override {
        if(sync()!=0)return traits_type::eof();
        if(!traits_type::eq_int_type(value,traits_type::eof())){*pptr()=traits_type::to_char_type(value);pbump(1);}
        return traits_type::not_eof(value);
    }
private:std::ostream& destination_;Core::DiagnosticExportQueue queue_;std::array<char,4096> staging_{};
};
#endif

class JetEngineApp final : public IApp {
public:
    JetEngineApp() noexcept : lifecyclePolicy_(CurrentHostPlatform()) {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        applicationConstructedAt_ = std::chrono::steady_clock::now();
        events_.reserve(1280);gameDiagnostics_.reserve(448);coreCriticalEvents_.reserve(1024);
#endif
        mSettings.mWidth = 1280;
        mSettings.mHeight = 720;
        mSettings.mDragToResize = true;
        mSettings.mCentered = true;
    }

    bool Init() override {
        if (runtime_) {
            if (runtime_->Session() != EngineRuntime::SessionState::Terminated) {
                Record("Initialize.RetainedSession", "Cleanup is incomplete.", "Failure");
                return false;
            }
            runtime_.reset();
            graphics_.reset();
        }
        if (!bootstrapInitialized_) {
            const auto built = BuildLauncherProjectBootstrap(IApp::argc, IApp::argv, bootstrap_,
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
                InputDiagnosticFlag("JETENGINE_LEVEL_STREAMING_PROBE","debug.jetengine.level_probe"),
                InputDiagnosticFlag("JETENGINE_COMPONENT_PROBE","debug.jetengine.component_probe"),
                InputDiagnosticFlag("JETENGINE_MESH_MODEL_PROBE","debug.jetengine.mesh_model_probe")
#else
                false,false,false
#endif
            );
            if (!built) {
                Record("Bootstrap.Create", built.Message().c_str(), "Failure");
                return false;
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
        gpuProbeComplete_=false;
        preparationHoldFrames_=0;
        shutdownLifecycleRecorded_ = false;
        worldCloseLifecycleRecorded_ = false;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        std::filesystem::create_directories("Captures");
        std::filesystem::create_directories("Lifecycle");
#endif
        fsSetPathForResourceDir(pSystemFileIO, RD_SCREENSHOTS, "Captures/");
        if(!cookedBytes_){
            CookedByteSourceLimits limits;
#if defined(ANDROID)
            limits.maxRequests=64;limits.maxReservedChunkBytes=4ULL*1024*1024;limits.maxCpuAllocationBytes=96ULL*1024*1024;
#endif
            cookedBytes_=CreateCookedContentByteSource(limits);
        }
        if(!cookedBytes_->Restart()){return false;}
        // Byte-adapter readiness only: no asset identity/format interpretation
        // occurs in the host. Typed content policy belongs to Asset/projects.
        Asset::ByteReadTicket readiness;
        const auto started=std::chrono::steady_clock::now();
        auto byteResult=cookedBytes_->BeginRead({"Cooked/manifest.json",0,64,nextSessionGeneration},readiness);
        Asset::ByteReadCompletion completion;
        while(byteResult){
            byteResult=cookedBytes_->Poll(readiness,completion);
            if(!byteResult || completion.state!=Asset::ByteReadState::Pending){break;}
            if(std::chrono::steady_clock::now()-started>std::chrono::seconds(5)){(void)cookedBytes_->Cancel(readiness);cookedBytes_->StopAndJoin();break;}
            std::this_thread::yield();
        }
        const bool bytesReady=byteResult && completion.state==Asset::ByteReadState::Ready && completion.bytes.size==64;
        if(readiness.IsValid()){(void)cookedBytes_->Release(readiness);}
        Record("Content.Bytes",bytesReady ? "bytes=64" : "unavailable",bytesReady ? "Success" : "Failure");
#if defined(ANDROID) && defined(JETENGINE_DEBUG)
        RAW_LOGF(eINFO,"JetEngineCookedBytes status=%s;bytes=%u;microseconds=%llu",bytesReady ? "ready" : "failed",bytesReady ? 64U : 0U,
            static_cast<unsigned long long>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-started).count()));
#endif
        if(!bytesReady){cookedBytes_->StopAndJoin();return false;}

        graphics_ = ForgeBackend::CreateForgeGraphicsDevice(nextSessionGeneration);
#if JETENGINE_ENABLE_AUTOMATION
        const auto failureStage = automation_.FailureStage() == AutomationFailureStage::Initialize
            ? EngineRuntime::RuntimeFailureStage::Initialize
            : (automation_.FailureStage() == AutomationFailureStage::LoadSurface
                ? EngineRuntime::RuntimeFailureStage::LoadRenderSurface
                : EngineRuntime::RuntimeFailureStage::None);
#else
        constexpr auto failureStage = EngineRuntime::RuntimeFailureStage::None;
#endif
        Asset::ProjectContentLimits contentLimits;
#if defined(ANDROID)
        contentLimits.validation.maxPayloadBytes=16ULL*1024*1024;contentLimits.maxCpuBytes=96ULL*1024*1024-4ULL*1024*1024-32ULL*1024*1024-cookedBytes_->Stats().metadataBytes;
#else
        contentLimits.maxCpuBytes=256ULL*1024*1024-8ULL*1024*1024-88ULL*1024*1024-cookedBytes_->Stats().metadataBytes;
#endif
        auto reserved=ReserveSourceResources(bootstrap_.SourceResources(),contentLimits);
        if(!reserved){Record("Content.SourceBudget",{},"Failure");return false;}
        if (bootstrap_.applicationSource) {
            runtime_ = std::make_unique<EngineRuntime::EngineRuntime>(*graphics_, *bootstrap_.applicationSource,
                nextSessionGeneration, EngineRuntime::RuntimeFailureInjection{failureStage},
                cookedBytes_.get(), bootstrap_.content, contentLimits, DiagnosticObserver());
        } else {
        runtime_ = std::make_unique<EngineRuntime::EngineRuntime>(*graphics_, bootstrap_.gameFactory,
                                                                  nextSessionGeneration,
                                                                  EngineRuntime::RuntimeFailureInjection{failureStage},cookedBytes_.get(),bootstrap_.content,contentLimits,DiagnosticObserver());
        }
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
        result = lifecyclePolicy_.CommitSessionInitialized(runtime_->GameWorldId(),bootstrap_.applicationSource&&bootstrap_.applicationSource->BootOptions().policy==EngineRuntime::WorldStartupPolicy::Deferred);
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
        if(!RegisterInputBindings()){Exit();return false;}
        if(runtime_->GameWorldId())RecordWorldOpen();
        return true;
    }

    void Exit() override {
        inputSource_.Shutdown();
        inputAssembler_.CloseInputEpoch();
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
            AppendGameDiagnostics();
            if (runtime_->Session() != EngineRuntime::SessionState::Terminated) {
                Record("FinalizeShutdown.RetainedSession", "Preserving Runtime, device and worker ownership.", "Failure");
                WriteLifecycleReport();
                return;
            }
            (void)lifecyclePolicy_.CommitFinalExit();
            runtime_.reset();
        }
        if(cookedBytes_){cookedBytes_->StopAndJoin();}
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
            if (runtime_->Session() == EngineRuntime::SessionState::Terminated)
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

    static void ReportFrameTiming(const FrameTimingProbe::Summary& value){
        RAW_LOGF(eINFO,"JetEngineP2Frame frames=%llu;seconds=%.3f;frameP95_ms=%.3f;frameP99_ms=%.3f;callbackP95_ms=%.3f;callbackP99_ms=%.3f;tail=%llu;gpuTimestamp=Unavailable;binWidth_ms=0.5\n",
            static_cast<unsigned long long>(value.frames),value.seconds,value.frame95,value.frame99,value.work95,value.work99,static_cast<unsigned long long>(value.tail));
    }
    bool FrameProfilingEnabled()const {
#if defined(ANDROID)
        char property[PROP_VALUE_MAX]={};return __system_property_get("debug.jetengine.p2_profile",property)>0&&std::strcmp(property,"1")==0;
#else
        const char* value=std::getenv("JETENGINE_P2_PROFILE");return value&&std::strcmp(value,"1")==0;
#endif
    }
    void Update(float deltaTime) override {
        FrameTimingProbe::Scope timing(frameTiming_,false,&ReportFrameTiming,FrameProfilingEnabled());
        if (!runtime_) { return; }
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        char action[128]={};
#if JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        (void)__system_property_get("debug.jetengine.lifecycle_action",action);
#else
        if(const char* requested=std::getenv("JETENGINE_LIFECYCLE_ACTION"))(void)std::snprintf(action,sizeof(action),"%s",requested);
        // Explicit debug host control only; never a runtime/content file API.
        if(const char* control=std::getenv("JETENGINE_LIFECYCLE_CONTROL")){std::ifstream file(control);file.getline(action,sizeof(action));}
#endif
        if(action[0]&&std::strcmp(action,lastLifecycleAction_)!=0){
            (void)std::snprintf(lastLifecycleAction_,sizeof(lastLifecycleAction_),"%s",action);
            if(std::strncmp(action,"world:",6)==0){
                World::WorldDesc desc;desc.name="LifecycleValidationWorld";
                const auto requested=runtime_->RequestOpenWorld(std::move(desc));
                RAW_LOGF(eINFO,"JetEngineLifecycleAction action=world;outcome=%s\n",requested?"Success":"Failure");
            }else if(std::strncmp(action,"surface:",8)==0){
                // Exercise the real platform reload and swapchain retirement
                // while retaining the current native window/session/World.
                RAW_LOGF(eINFO,"JetEngineLifecycleAction action=surface;outcome=Requested\n");
                ReloadDesc reload{RELOAD_TYPE_RENDERTARGET};requestReload(&reload);
            }else if(std::strncmp(action,"reset:",6)==0){
                RAW_LOGF(eINFO,"JetEngineLifecycleAction action=reset;outcome=Requested\n");
                ResetDesc reset{};reset.mType=RESET_TYPE_API_SWITCH;requestReset(&reset);
            }else if(std::strncmp(action,"quit:",5)==0){
                RAW_LOGF(eINFO,"JetEngineLifecycleAction action=quit;outcome=Requested\n");requestShutdown();
#if JETENGINE_ENABLE_AUTOMATION
            }else if(std::strncmp(action,"capture:",8)==0){
                const char* tag=action[8]?action+8:"mesh_model";
                const bool ok=ForgeBackend::RequestForgeScreenshot(*graphics_,tag);
                RAW_LOGF(eINFO,"JetEngineLifecycleAction action=capture;tag=%s;outcome=%s\n",tag,ok?"Success":"Failure");
#endif
            }
        }
#endif
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        if(InputDiagnosticFlag("JETENGINE_LEVEL_LIFECYCLE_PROBE","debug.jetengine.level_lifecycle")&&runtime_->GetStartupStatus().state==EngineRuntime::StartupState::Preparing&&preparationHoldFrames_<90){
            // Retain real pending owners while the platform recreates its surface.
            if(++preparationHoldFrames_==6){RAW_LOGF(eINFO,"JetEngineLifecyclePreparing session=%llu;world=%llu;surface=Requested\n",(unsigned long long)runtime_->SessionGeneration(),(unsigned long long)runtime_->GameWorldId());ReloadDesc reload{RELOAD_TYPE_RENDERTARGET};requestReload(&reload);}
            if(preparationHoldFrames_>1)return;
        }
#endif
        auto reading=SampleDevice(); // Drain even when this host skips presentation/update.
        if (!lifecyclePolicy_.CanDraw()) {inputAssembler_.QueueInterruption();return;}
        const auto focus=inputFocus_.Observe(mSettings.mFocused);
        if(focus==InputFocusTracker::Transition::Lost)inputAssembler_.QueueInterruption();
        reading.focused=reading.focused && inputFocus_.IsFocused();
        const Application::InputSnapshot input=inputAssembler_.Assemble(reading);
        if(inputSource_.IsClosed() || inputAssembler_.IsClosed()){Record("Input.Closed",{},"Failure");mSettings.mQuit=true;return;}
        TraceInputFrame("translated",input);
        const auto previousWorld=runtime_->GameWorldId();const auto previousGeneration=CurrentWorldGeneration();
        const auto result = runtime_->Tick(deltaTime, input);
        if(result&&runtime_->GameWorldId()&&runtime_->GameWorldId()!=previousWorld){
            if(previousWorld)RecordWorldEvent("world.close",previousWorld,previousGeneration);
            (void)lifecyclePolicy_.ObserveWorldIdentity(runtime_->GameWorldId());worldCloseLifecycleRecorded_=false;RecordWorldOpen();
        }
        if(result)TraceInputFrame("committed",runtime_->CurrentInput());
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
        FrameTimingProbe::Scope timing(frameTiming_,true,&ReportFrameTiming,FrameProfilingEnabled());
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        if(!gpuProbeComplete_ && InputDiagnosticFlag("JETENGINE_GPU_PROBE","debug.jetengine.gpu_probe")){
            gpuProbeComplete_=true;ForgeBackend::ForgeLifetimeProbeResult witness;
            const auto checked=ForgeBackend::ValidateForgeResourceLifetime(*graphics_,witness);
            RAW_LOGF(eINFO,"JetEngineGpuLifetimeProbe outcome=%s;epoch=%llu;allocationBytes=%llu;submitted=%llu;completed=%llu;nativePending=%u;retained=%u;discardResolved=%u\n",
                checked?"Success":"Failure",static_cast<unsigned long long>(witness.deviceEpoch),static_cast<unsigned long long>(witness.allocationBytes),
                static_cast<unsigned long long>(witness.submittedSerial),static_cast<unsigned long long>(witness.completedSerial),
                witness.nativeFencePending?1U:0U,witness.retainedUntilFence?1U:0U,witness.discardResolved?1U:0U);
            if(!checked){mSettings.mQuit=true;return;}
            ForgeBackend::ForgeUploadProbeResult transfer;
            const auto uploaded=ForgeBackend::ValidateForgeUploads(*graphics_,transfer);
            RAW_LOGF(eINFO,"JetEngineGpuUploadProbe outcome=%s;epoch=%llu;bufferBytes=%llu;peakFrameBytes=%llu;frameAllowance=%llu;frames=%u;partialPending=%u;finalResident=%u\n",
                uploaded?"Success":"Failure",static_cast<unsigned long long>(transfer.deviceEpoch),static_cast<unsigned long long>(transfer.bufferBytes),
                static_cast<unsigned long long>(transfer.peakFrameBytes),static_cast<unsigned long long>(transfer.frameAllowance),transfer.frames,transfer.partialPending?1U:0U,transfer.finalResident?1U:0U);
            if(!uploaded){mSettings.mQuit=true;return;}
        }
#endif
#if JETENGINE_ENABLE_AUTOMATION
        const bool resetRunReady = !automation_.InjectDeviceReset() || runState_.postResetFrameObserved;
        if (automation_.Enabled() && automation_.CaptureTriangle() && resetRunReady &&
            sessionFrames_ >= 1 && runtime_->LastRenderedItemCount()>0 &&
            runtime_->LastRenderedItemCount()==runtime_->LastExtractedItemCount() && !runState_.screenshotRequested) {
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
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        if(resourceSample_++%120==0){
            GraphicsRHI::GraphicsResourceStats gpu;
            if(graphics_->QueryResourceStats(gpu)){
                const auto cpu=runtime_->AssetStats();const auto io=cookedBytes_->Stats();
                const auto content=runtime_->ContentResources();
                const auto totalCpu=cpu.allocatedBytes+gpu.cpuUploadCopyBytes+gpu.cpuMappedStagingBytes+gpu.metadataBytes+io.metadataBytes+io.reservedBytes+runtime_->RenderContentMetadataBytes()+bootstrap_.SourceResources().planBytes;
                RAW_LOGF(eINFO,"JetEngineResources profile=%s;cpuAllocated=%llu;cpuAsset=%llu;cpuIo=%llu;cpuUpload=%llu;gpuAllocated=%llu;gpuResident=%llu;gpuUploading=%llu;gpuRetiring=%llu;gpuPeak=%llu;uploadFrame=%llu;pendingUploads=%u;demands=%u;cacheHits=%llu;cpuAssetPeak=%llu;cpuIoPeak=%llu;cpuUploadPeak=%llu;gpuRetiringPeak=%llu;submitted=%llu;completed=%llu;ioPending=%u;ioPeak=%u;assetPending=%u\n",
                    bootstrap_.resourceProfileHash,static_cast<unsigned long long>(totalCpu),static_cast<unsigned long long>(cpu.allocatedBytes),static_cast<unsigned long long>(io.reservedBytes),
                    static_cast<unsigned long long>(gpu.cpuUploadCopyBytes),static_cast<unsigned long long>(gpu.allocatedBytes),static_cast<unsigned long long>(gpu.residentBytes),
                    static_cast<unsigned long long>(gpu.uploadingBytes),static_cast<unsigned long long>(gpu.retiringBytes),static_cast<unsigned long long>(gpu.peakAllocatedBytes),
                    static_cast<unsigned long long>(gpu.uploadBytesThisFrame),gpu.pendingUploads,cpu.demands,static_cast<unsigned long long>(cpu.cacheHits),
                    static_cast<unsigned long long>(cpu.peakBytes),static_cast<unsigned long long>(io.peakReservedBytes),static_cast<unsigned long long>(gpu.peakCpuUploadCopyBytes),static_cast<unsigned long long>(gpu.peakRetiringBytes),
                    static_cast<unsigned long long>(gpu.submittedSerial),static_cast<unsigned long long>(gpu.completedSerial),io.outstanding,io.peakOutstanding,cpu.pending);
                RAW_LOGF(eINFO,"JetEngineLevelMemory planCurrent=%llu;planPeak=%llu;planReserved=%llu;nativeRequested=%llu;nativeReserved=%llu;frameworkMetadata=%llu;retainedOwners=%u;heldPackets=%u\n",
                    static_cast<unsigned long long>(content.memory.planCurrent),static_cast<unsigned long long>(content.memory.planPeak),
                    static_cast<unsigned long long>(content.memory.planReserved),static_cast<unsigned long long>(content.memory.nativeRequested),
                    static_cast<unsigned long long>(content.memory.nativeReserved),static_cast<unsigned long long>(content.memory.frameworkMetadata),
                    content.memory.retainedOwners,content.heldPackets);
            }
        }
#endif
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        if (firstTrianglePresentationMs_ < 0 && runtime_->LastRenderedItemCount()>0 &&
            runtime_->LastRenderedItemCount()==runtime_->LastExtractedItemCount()) {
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

    const char* GetName() override { return "JetEngine"; }

private:
    Core::Owned<CookedByteReadWorker> cookedBytes_;
    static FoundationReloadKind ToReloadKind(const ReloadDesc* reload) noexcept {
        if (reload && reload->mType != RELOAD_TYPE_ALL && (reload->mType & RELOAD_TYPE_RESIZE)) {
            return FoundationReloadKind::Resize;
        }
        if (reload && reload->mType != RELOAD_TYPE_ALL && (reload->mType & RELOAD_TYPE_RENDERTARGET)) {
            return FoundationReloadKind::RenderTarget;
        }
        return FoundationReloadKind::All;
    }

    // Subscribe on the native owner thread after the foundation initializes its
    // window/callbacks. Shutdown detaches before session storage is destroyed.
    bool RegisterInputBindings() {
#if defined(ANDROID)
        const bool attached=inputSource_.Attach(nativeApp);
#else
        const bool attached=pWindow && inputSource_.Attach(pWindow->handle.window);
#endif
        const std::size_t resolved=attached?kNativeInputBindingCount:0;
        char detail[64] = {};
        // NOLINTNEXTLINE(cert-err33-c) -- truncation is impossible for two
        // small integers, and a diagnostic must never fail startup.
        (void)std::snprintf(detail, sizeof(detail), "resolved=%llu;expected=%llu",
                            static_cast<unsigned long long>(resolved),
                            static_cast<unsigned long long>(kNativeInputBindingCount));
        const bool complete = resolved == kNativeInputBindingCount;
        Record("Input.Bindings", detail, complete ? "Success" : "Failure");
        RecordLifecycle("input.bindings", detail, complete ? "success" : "failure");
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        inputDrop_=InputDiagnosticFlag("JETENGINE_INPUT_DROP","debug.jetengine.input_drop");
        inputTrace_=inputDrop_ || InputDiagnosticFlag("JETENGINE_INPUT_TRACE","debug.jetengine.input_trace");
        inputEffectSink_.enabled=inputTrace_;
        if(inputTrace_)inputSource_.SetTrace(&TraceNativeInput);
        if(inputTrace_)RAW_LOGF(eINFO,"JetEngineInputReady resolved=%llu;drop=%u\n",static_cast<unsigned long long>(resolved),inputDrop_?1U:0U);
#endif
        return complete;
    }

    EngineRuntime::IGameDiagnosticSink* DiagnosticObserver() noexcept {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        // Startup callbacks precede input binding. Honor the existing trace
        // opt-in before Runtime initialization so startup evidence is visible.
        inputEffectSink_.enabled=InputDiagnosticFlag("JETENGINE_LEVEL_STREAMING_PROBE","debug.jetengine.level_probe") || InputDiagnosticFlag("JETENGINE_INPUT_TRACE","debug.jetengine.input_trace") ||
            InputDiagnosticFlag("JETENGINE_INPUT_DROP","debug.jetengine.input_drop");
        inputEffectSink_.context=this;
        inputEffectSink_.forward=[](void* owner,const char* stage,const char* message) noexcept {
            static_cast<JetEngineApp*>(owner)->ForwardGameDiagnostic(stage,message);
        };
        return &inputEffectSink_;
#else
        return nullptr;
#endif
    }
    void ForwardGameDiagnostic(const char* stage,const char* message) noexcept {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
        // Preserve the complete bounded acceptance marker before Core's compact
        // ordinary text projection. Phase is explicitly unavailable on this seat.
        Core::DiagnosticText<48> boundedStage;Core::DiagnosticText<512> boundedMessage;
        const bool stageLost=boundedStage.Assign(stage);const bool messageLost=boundedMessage.Assign(message);
        if(stageLost||messageLost)diagnosticEvidenceLost_=true;
        if(gameDiagnostics_.size()==448){gameDiagnostics_.erase(gameDiagnostics_.begin());if(hostOrdinaryDropped_!=UINT64_MAX)++hostOrdinaryDropped_;}
        if(gameObserverSequence_!=UINT64_MAX)++gameObserverSequence_;
        gameDiagnostics_.push_back({gameObserverSequence_,boundedStage,"",
            runtime_?runtime_->SessionGeneration():0,lifecyclePolicy_.SurfaceGeneration(),
            CurrentWorldGeneration(),boundedMessage});
#endif
#if JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        // Opaque game records: no project-stage recognition and no recorder
        // allocation/retention on Android. Phase is unavailable on this narrow
        // observer, so it is explicitly empty instead of inventing a phase.
        const std::string line="JetEngineGameDiagnostic {\"schema\":1,\"stage\":\""+JsonEscape(stage?stage:"")+
            "\",\"phase\":\"\",\"sessionGeneration\":"+std::to_string(runtime_?runtime_->SessionGeneration():0)+
            ",\"surfaceGeneration\":"+std::to_string(runtime_?runtime_->SurfaceGeneration():0)+
            ",\"worldGeneration\":"+std::to_string(CurrentWorldGeneration())+",\"message\":\""+JsonEscape(message?message:"")+"\"}";
        RAW_LOGF(eINFO,"%s\n",line.c_str());
#else
        (void)stage;(void)message;
#endif
    }
    void TraceInputFrame(const char* phase,const Application::InputSnapshot& input) const {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        if(inputTrace_ && (lastDrainedEvents_ || input.discontinuity))
            RAW_LOGF(eINFO,"JetEngineInputFrame phase=%s;sample=%llu;epoch=%llu;events=%u;sourceLast=%llu;drained=%llu;drop=%u;down=%llu;pressed=%llu;released=%llu\n",
                phase,static_cast<unsigned long long>(input.sampleSequence),static_cast<unsigned long long>(input.inputEpoch),input.events.count,
                static_cast<unsigned long long>(inputSource_.LastNativeSequence()),static_cast<unsigned long long>(lastDrainedEvents_),inputDrop_?1U:0U,
                static_cast<unsigned long long>(input.down),static_cast<unsigned long long>(input.pressed),static_cast<unsigned long long>(input.released));
#else
        (void)phase;(void)input;
#endif
    }

    // Queue cancellation for the next real Input phase; unload never ticks gameplay.
    void PublishInputInterruption(const char* reasonName) {
        inputAssembler_.QueueInterruption();
        inputSource_.QueueRebaseline();
        Record("Input.Interrupt", reasonName, "Success");
    }

    // Drain even during capture suppression; discarded input cannot backlog.
    [[nodiscard]] DeviceEventBatch SampleDevice() noexcept {
        auto reading=inputSource_.Poll();
        lastDrainedEvents_=reading.count;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        if(inputDrop_){reading.count=0;reading.baselineHeld=0;reading.baselineContactCount=0;reading.baselinePointerPresent=false;}
#endif
#if JETENGINE_ENABLE_AUTOMATION
        if (automation_.Enabled() && automation_.CaptureTriangle()) {reading.count=0;reading.focused=false;reading.baselineTrustworthy=false;}
#endif
        return reading;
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
#if defined(ANDROID) && defined(JETENGINE_DEBUG) || !defined(ANDROID) && JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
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
        const bool critical=!stage || (std::strcmp(stage,"Tick")!=0 && std::strcmp(stage,"RenderFrame")!=0) || !outcome || std::strcmp(outcome,"Success")!=0;
        if(critical && hostCriticalCount_==1024){if(hostCriticalDropped_!=UINT64_MAX)++hostCriticalDropped_;return;}
        if(!critical && hostOrdinaryCount_==256){
            const auto oldest=std::find_if(events_.begin(),events_.end(),[](const auto& value){return !value.critical;});
            events_.erase(oldest);--hostOrdinaryCount_;if(hostOrdinaryDropped_!=UINT64_MAX)++hostOrdinaryDropped_;
        }
        events_.push_back({stage ? stage : "Unknown", reason ? reason : "",
                           outcome ? outcome : "Unknown",
                           lifecyclePolicy_.SessionGeneration(),
                           lifecyclePolicy_.SurfaceGeneration(), lifecyclePolicy_.WorldId(),
                           CurrentWorldGeneration(),critical});
        if(critical)++hostCriticalCount_;else ++hostOrdinaryCount_;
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
        if(hostCriticalCount_<1024){events_.push_back({stage, "", "Success", lifecyclePolicy_.SessionGeneration(),
                           lifecyclePolicy_.SurfaceGeneration(), worldId, worldGeneration});++hostCriticalCount_;}
        else if(hostCriticalDropped_!=UINT64_MAX)++hostCriticalDropped_;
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
        const auto& recorder=runtime_->Diagnostics();
        const auto& recorded = recorder.Events();
        const auto session=runtime_->SessionGeneration();
        if(diagnosticCursorSession_!=session){gameDiagnosticCursor_=0;diagnosticCursorSession_=session;}
        const auto& retention=recorder.Retention();
        if(retention.Inconclusive())diagnosticEvidenceLost_=true;
        if(retentionSession_!=runtime_->SessionGeneration()){lastCoreRetention_={};retentionSession_=runtime_->SessionGeneration();}
        const auto add=[](std::uint64_t& total,std::uint64_t current,std::uint64_t previous){const auto delta=current>=previous?current-previous:current;total=delta>UINT64_MAX-total?UINT64_MAX:total+delta;};
        add(coreRetention_.ordinaryAccepted,retention.ordinaryAccepted,lastCoreRetention_.ordinaryAccepted);
        add(coreRetention_.criticalAccepted,retention.criticalAccepted,lastCoreRetention_.criticalAccepted);
        add(coreRetention_.ordinaryDropped,retention.ordinaryDropped,lastCoreRetention_.ordinaryDropped);
        add(coreRetention_.criticalDropped,retention.criticalDropped,lastCoreRetention_.criticalDropped);
        add(coreRetention_.truncated,retention.truncated,lastCoreRetention_.truncated);
        add(coreRetention_.criticalTruncated,retention.criticalTruncated,lastCoreRetention_.criticalTruncated);
        lastCoreRetention_=retention;
        // Full game markers arrive through the bounded observer above. Copying
        // compact Core projections here would duplicate or truncate witnesses.
        for(const auto& event:recorded){
            if(!event.critical || event.sequence<=gameDiagnosticCursor_)continue;
            gameDiagnosticCursor_=event.sequence;
            if(coreCriticalEvents_.size()==1024){diagnosticEvidenceLost_=true;if(hostCriticalDropped_!=UINT64_MAX)++hostCriticalDropped_;continue;}
            coreCriticalEvents_.push_back(event);
        }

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
        std::ofstream file("Lifecycle/entry-lifecycle.json.pending", std::ios::trunc);
        DiagnosticReportBuffer exportBuffer(file);
        std::ostream output(&exportBuffer);
        const bool lost=diagnosticEvidenceLost_||hostCriticalDropped_!=0;
        output << "{\n  \"diagnosticsInconclusive\": " << (lost?"true":"false")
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
            if (!event.reason.empty()) { output << ",\"reason\":\"" << JsonEscape(event.reason) << "\""; }
            output << ",\"outcome\":\"" << event.outcome.c_str() << "\",\"sessionGeneration\":"
                   << event.sessionGeneration << ",\"surfaceGeneration\":" << event.surfaceGeneration
                   << ",\"worldId\":" << event.worldId
                   << ",\"worldGeneration\":" << event.worldGeneration << '}';
            output << (index + 1 == events_.size() ? "\n" : ",\n");
        }
        // Additive, separate array: the host's own `events` schema is what the
        // 004 reload assertions consume, so game-authored markers get their
        // own section instead of changing the shape of an existing one.
        output << "  ],\n  \"coreCritical\": [\n";
        for(std::size_t index=0;index<coreCriticalEvents_.size();++index){const auto& event=coreCriticalEvents_[index];
            output << "    {\"sequence\":" << event.sequence << ",\"stage\":\"" << JsonEscape(event.stage)
                << "\",\"phase\":\"" << JsonEscape(event.phaseName) << "\",\"outcome\":" << static_cast<int>(event.outcome)
                << ",\"sessionGeneration\":" << event.sessionGeneration << ",\"surfaceGeneration\":" << event.surfaceGeneration
                << ",\"worldGeneration\":" << event.worldGeneration << ",\"message\":\"" << JsonEscape(event.message) << "\"}";
            output << (index+1==coreCriticalEvents_.size()?"\n":",\n");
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
            std::chrono::steady_clock::now() - applicationConstructedAt_).count();
        output << "  ],\n  \"firstTrianglePresentationMs\": " << firstTrianglePresentationMs_
               << ",\n  \"applicationElapsedMs\": " << elapsed << "\n}\n";
        output.flush();
        file.close();
        if(!output || !file || exportBuffer.Inconclusive()){RAW_LOGF(eERROR,"JetEngine diagnostics export Inconclusive: sink failure/backpressure.");return;}
        std::error_code commitError;
        std::filesystem::rename("Lifecycle/entry-lifecycle.json.pending","Lifecycle/entry-lifecycle.json",commitError);
        if(commitError)RAW_LOGF(eERROR,"JetEngine diagnostics export Inconclusive: commit failure.");
#endif
    }

    LauncherProjectBootstrap bootstrap_{};
#if JETENGINE_ENABLE_AUTOMATION
    AutomationOptions automation_{};
    AutomationRunState runState_{};
#endif
    std::unique_ptr<GraphicsRHI::IGraphicsDevice> graphics_;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
    InputEffectSink inputEffectSink_;
#endif
    std::unique_ptr<EngineRuntime::EngineRuntime> runtime_;
    std::size_t lastDrainedEvents_=0;
    bool inputTrace_=false,inputDrop_=false;
    bool gpuProbeComplete_=false;
    unsigned preparationHoldFrames_=0;
    std::uint64_t resourceSample_=0;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
    char lastLifecycleAction_[128]={};
#endif
    FrameTimingProbe frameTiming_;
    FoundationHostLifecyclePolicy lifecyclePolicy_;
    // Storage survives reset, but each session detaches then reattaches native
    // callbacks. Issued sequences/activation keys never restart or wrap.
    NativeInputAdapter inputSource_;
    InputSampleAssembler inputAssembler_;
    // The focus level the previous updated frame saw, retained for the same
    // reason and with the same lifetime as the two above: an excursion has to
    // be recognised once, and the object that recognises it must outlive the
    // device-reset cycle.
    InputFocusTracker inputFocus_;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
    std::vector<HostLifecycleEvent> events_;
    std::vector<GameDiagnosticEvent> gameDiagnostics_;
    std::vector<Core::RuntimeDiagnostic> coreCriticalEvents_;
    std::uint64_t gameDiagnosticCursor_ = 0, diagnosticCursorSession_=0,gameObserverSequence_=0;
    std::uint64_t hostOrdinaryDropped_=0,hostCriticalDropped_=0;
    std::size_t hostOrdinaryCount_=0,hostCriticalCount_=0;
    Core::DiagnosticRetentionStats coreRetention_{},lastCoreRetention_{};std::uint64_t retentionSession_=0;
    bool diagnosticEvidenceLost_=false;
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

#if defined(ANDROID)
void android_main(struct android_app* app) {
    IApp::argc=0;IApp::argv=nullptr;
    static JetEngine::Launcher::Private::JetEngineApp application;
    JetEngine::Launcher::Private::nativeApp=app;
    (void)RUN_APPLICATION_MAIN(0,nullptr,application,app);
    JetEngine::Launcher::Private::nativeApp=nullptr;
}
#else
DEFINE_APPLICATION_MAIN(JetEngine::Launcher::Private::JetEngineApp)
#endif
