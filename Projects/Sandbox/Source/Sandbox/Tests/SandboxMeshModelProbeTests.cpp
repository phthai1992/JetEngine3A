#include "SandboxLevelStreamingApplication.h"
#include "LevelStartupFixture.h"
#include "ResidencyTestBackend.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "RuntimeDiagnostic.h"
#include "World.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>
namespace {
template <typename GameArg>
JetEngine::EngineRuntime::EngineRuntimeConfig MakeTestRuntimeConfig(
    JetEngine::RenderBackend::IRenderBackend& backend, GameArg&& game,
    JetEngine::EngineRuntime::RuntimeSessionGeneration generation,
    JetEngine::EngineRuntime::RuntimeFailureInjection failureInjection = JetEngine::EngineRuntime::RuntimeFailureInjection{},
    JetEngine::Asset::IAssetByteSource* bytes = nullptr,
    const JetEngine::Asset::ProjectContentDesc* content = nullptr,
    JetEngine::Asset::ProjectContentLimits contentLimits = {},
    JetEngine::EngineRuntime::IGameDiagnosticSink* observer = nullptr,
    std::uint32_t preparationWorkers = 0) {
    JetEngine::EngineRuntime::EngineRuntimeConfig cfg{};
    cfg.renderBackend = &backend;
    if constexpr (std::is_base_of_v<JetEngine::EngineRuntime::IGameInstanceSource,
                                    std::remove_cv_t<std::remove_reference_t<GameArg>>>) {
        cfg.gameSource = &game;
    } else {
        cfg.gameFactory = game;
    }
    cfg.sessionGeneration = generation;
    cfg.failureInjection = failureInjection;
    cfg.assetBytes = bytes;
    cfg.startupContent = content;
    cfg.contentLimits = contentLimits;
    cfg.diagnosticObserver = observer;
    cfg.preparationWorkers = preparationWorkers;
    return cfg;
}
} // namespace

using namespace JetEngine;

namespace {

struct MeshModelProbeWitness final : EngineRuntime::IGameDiagnosticSink {
    bool mainSetup = false;
    bool baseline = false;
    bool visualReady = false;
    bool needSurface = false;
    bool surfaceOk = false;
    bool finalEvent = false;
    bool done = false;
    bool contextLoss = false;
    unsigned cycleCount = 0;
    int lastCycle = -1;
    unsigned contextParts = 0;
    std::string lastLine;

    void Record(const char* stage, const char* text) noexcept override {
        if (!stage || !text)
            return;
        if (!std::strcmp(stage, "Probe.ContextLoss")) {
            contextLoss = true;
            return;
        }
        if (!std::strcmp(stage, "Probe.ContextPart")) {
            ++contextParts;
            return;
        }
        if (std::strcmp(stage, "Sandbox.MeshModelProbe") != 0)
            return;
        lastLine = text;
        if (std::strstr(text, "event=main_setup;authored=4;runtime=2;total=6;nodes=4"))
            mainSetup = true;
        if (std::strstr(text, "event=baseline;"))
            baseline = true;
        if (std::strstr(text, "event=visual_ready;cycle=0;instances=12;") &&
            std::strstr(text, "unused=0"))
            visualReady = true;
        if (std::strstr(text, "event=need_surface;"))
            needSurface = true;
        if (std::strstr(text, "event=surface_ok;"))
            surfaceOk = true;
        if (std::strstr(text, "event=cycle;")) {
            int n = -1;
            if (std::sscanf(text, "event=cycle;n=%d;", &n) == 1 && n == lastCycle + 1) {
                lastCycle = n;
                ++cycleCount;
            }
        }
        if (std::strstr(text, "event=final;cycles=100;instances=12;") &&
            std::strstr(text, "plan=0;ret=0;unused=0")) {
            finalEvent = true;
        }
        if (std::strstr(text, "event=done;cycles=100;") && std::strstr(text, "replays=0")) {
            done = true;
        }
    }
};

} // namespace

JET_TEST(
    "T091 Sandbox mesh-model probe completes 12-instance 100-cycle workflow in Debug and rejects conflicts/Release") {
    // Reject mixed probes before app construction
    {
        EngineRuntime::SourceBootOptions conflict{};
        conflict.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
        conflict.level.bytes[0] = 1;
        conflict.meshModelProbe = true;
        conflict.componentProbe = true;
        Core::Owned<EngineRuntime::IGameInstanceSource> src;
        auto r = Sandbox::CreateSandboxLevelStreamingApplication(conflict, src);
        JET_CHECK(r.Code() == Core::RuntimeResultCode::InvalidArgument && !src);

        conflict.componentProbe = false;
        conflict.resourceProbe = true;
        r = Sandbox::CreateSandboxLevelStreamingApplication(conflict, src);
        JET_CHECK(r.Code() == Core::RuntimeResultCode::InvalidArgument && !src);
    }

    Tests::FixtureLevelRecords content("Sandbox", "Main", "LevelRootModels");
    auto boot = content.boot;
    boot.meshModelProbe = true;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    auto appResult = Sandbox::CreateSandboxLevelStreamingApplication(boot, source);

#if !(JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS)
    JET_CHECK(!appResult && appResult.Code() == Core::RuntimeResultCode::Unsupported && !source);
    return;
#else
    JET_CHECK(appResult && source);
    Tests::CookedFixtureSource bytes;
    Tests::ResidencyTestBackend graphics;
    graphics.submitReady = true;
    graphics.completionLag = 1;
    MeshModelProbeWitness witness;

    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 16100u,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &content.descriptor, {}, &witness));
    JET_CHECK(runtime.Initialize({}));

    RenderBackend::RenderSurfaceDesc surface{};
    surface.width = 1280;
    surface.height = 720;
    surface.generation = 1;
    surface.colorFormat = RenderBackend::SurfaceFormat::R8G8B8A8Unorm;
    surface.imageCount = 2;
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surface));

    bool reloaded = false;
    for (unsigned step = 0; step < 30000 && !witness.done; ++step) {
        auto tr = runtime.Tick(0.016, {});
        if (!tr) {
            std::printf("[T091.Sandbox.Fail] Tick error: %s: %s (last=%s)\n", tr.Stage().c_str(),
                        tr.Message().c_str(), witness.lastLine.c_str());
        }
        JET_CHECK(tr);
        JET_CHECK(runtime.RenderFrame());
        if (witness.needSurface && !reloaded) {
            JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Resize));
            JET_CHECK(runtime.Tick(0.0, {}));
            surface.generation = 2;
            JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize, surface));
            reloaded = true;
        }
    }

    if (!witness.done) {
        const auto st = runtime.GetStartupStatus();
        std::printf(
            "[T091.Sandbox.Incomplete] cycles=%u startupState=%u code=%u world=%d last=%s\n",
            witness.cycleCount, unsigned(st.state), unsigned(st.code),
            runtime.CurrentWorld() != nullptr, witness.lastLine.c_str());
        for (const auto& ev : runtime.Diagnostics().Events()) {
            std::printf("[T091.Diag] stage=%s msg=%s\n", ev.stage.c_str(), ev.message.c_str());
        }
    }
    JET_CHECK(witness.mainSetup && witness.baseline && witness.visualReady);
    JET_CHECK(reloaded && witness.surfaceOk);
    JET_CHECK(witness.cycleCount == 100u && witness.lastCycle == 99);
    JET_CHECK(witness.finalEvent && witness.done && !witness.contextLoss);
    JET_CHECK(runtime.FinalizeShutdown());
#endif
}
