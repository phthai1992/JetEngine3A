#include "SandboxLevelStreamingApplication.h"
#include "LevelStartupFixture.h"
#include "ResidencyTestBackend.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "RuntimeDiagnostic.h"
#include <cstring>
#include <cstdio>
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
struct ProbeObservation final : EngineRuntime::IGameDiagnosticSink {
    bool done = false, streamGone = false, cameraAdded = false, cameraRemoved = false,
         cameraGap = false;
    unsigned pending = 0, ready = 0, ending = 0, expired = 0, hooks = 0;
    char last[96]{};
    std::array<std::array<char, 576>, 16> contexts{};
    unsigned contextCount = 0;
    bool contextOverflow = false;
    unsigned long long contextDomain = 0;
    void Record(const char* stage, const char* text) noexcept override {
        if (stage && text && !std::strcmp(stage, "Content.Operation")) {
            auto* value = std::strstr(text, "domain=");
            unsigned long long domain = 0;
            if (!value || std::sscanf(value, "domain=%llu", &domain) != 1 || !domain ||
                (contextDomain && contextDomain != domain))
                contextOverflow = true;
            else
                contextDomain = domain;
        }
        if (stage && text && std::strlen(text) > 95 &&
            (!std::strcmp(stage, "Content.Operation") || !std::strcmp(stage, "Play.Census"))) {
            if (contextCount == contexts.size())
                contextOverflow = true;
            else {
                auto& entry = contexts[contextCount++];
                const auto n =
                    std::snprintf(entry.data(), entry.size(), "stage=%s;message=%s", stage, text);
                if (n < 0 || n >= static_cast<int>(entry.size()))
                    contextOverflow = true;
            }
        }
        if (!stage || !text || std::strcmp(stage, "Sandbox.ComponentProbe"))
            return;
        std::snprintf(last, sizeof(last), "%s", text);
        if (std::strstr(text, "event=done;cycles=100"))
            done = true;
        if (std::strstr(text, "event=stream_gone"))
            streamGone = true;
        cameraAdded = std::strstr(text, "event=camera_added;") != nullptr;
        cameraRemoved = std::strstr(text, "event=camera_removed;") != nullptr;
        if (cameraRemoved)
            cameraGap = true;
        if (std::strstr(text, "event=camera_selected;which=first"))
            cameraGap = false;
        if (std::strstr(text, ";s=Pending;"))
            ++pending;
        if (std::strstr(text, ";s=Ready;"))
            ++ready;
        if (std::strstr(text, ";s=Ending;"))
            ++ending;
        if (std::strstr(text, ";s=Expired;"))
            ++expired;
        if (std::strstr(text, "event=hooks;"))
            ++hooks;
    }
};
}
JET_TEST(
    "Sandbox opt in component probe completes real codecs hundred cycles camera surface and Level cleanup headlessly") {
    Tests::FixtureLevelRecords content("Sandbox", "Main", "LevelRoot");
    auto boot = content.boot;
    boot.componentProbe = true;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(boot, source));
    Tests::CookedFixtureSource bytes;
    Tests::ResidencyTestBackend graphics;
    graphics.submitReady = true;
    graphics.completionLag = 1;
    ProbeObservation witness;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 1415,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &content.descriptor, {}, &witness));
    JET_CHECK(runtime.Initialize({}));
    RenderBackend::RenderSurfaceDesc surface;
    surface.width = 640;
    surface.height = 480;
    surface.generation = 1;
    surface.colorFormat = RenderBackend::SurfaceFormat::R8G8B8A8Unorm;
    surface.imageCount = 2;
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surface));
    bool reloaded = false, added = false, removed = false;
    unsigned emptyFrames = 0;
    for (unsigned n = 0; n < 3000 && !witness.done; ++n) {
        auto r = runtime.Tick(.02, {});
        if (!r)
            throw std::runtime_error(r.Stage() + ": " + r.Message());
        JET_CHECK(runtime.RenderFrame());
        if (witness.cameraGap) {
            JET_CHECK(runtime.LastExtractedItemCount() == 0);
            ++emptyFrames;
        }
        if (witness.cameraAdded) {
            added = true;
            JET_CHECK(runtime.LastExtractedItemCount() == 4);
            witness.cameraAdded = false;
        }
        if (witness.cameraRemoved) {
            removed = true;
            JET_CHECK(runtime.LastExtractedItemCount() == 0);
            witness.cameraRemoved = false;
        }
        if (witness.streamGone && !reloaded) {
            JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Resize));
            JET_CHECK(runtime.Tick(0, {}));
            surface.generation = 2;
            JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize, surface));
            reloaded = true;
        }
    }
    std::printf(
        "Sandbox headless component observation: done=%u reload=%u add=%u remove=%u pending=%u ready=%u ending=%u expired=%u hooks=%u last=%s\n",
        witness.done, reloaded, added, removed, witness.pending, witness.ready, witness.ending,
        witness.expired, witness.hooks, witness.last);
    JET_CHECK(emptyFrames >= 30 && graphics.completed < graphics.submitted);
    JET_CHECK(witness.done && reloaded && added && removed && witness.pending == 100 &&
              witness.ready == 100 && witness.ending == 100 && witness.expired == 100 &&
              witness.hooks == 100);
    unsigned critical = 0;
    for (const auto& e : runtime.Diagnostics().Events())
        if (e.stage == "Sandbox.ComponentProbe") {
            JET_CHECK(e.critical && e.stage.size() <= 31 && e.message.size() <= 95);
            ++critical;
        }
    // Reassemble every native context group against the original observer
    // bytes, keeping its protocol namespace separate from component failures.
    JET_CHECK(!witness.contextOverflow && witness.contextCount);
    std::array<std::array<std::string, 16>, 16> parts{};
    std::array<unsigned, 16> counts{};
    for (const auto& e : runtime.Diagnostics().Events())
        if (e.stage == "Probe.ContextPart") {
            unsigned long long domain = 0, serial = 0;
            unsigned index = 0, count = 0;
            int used = 0;
            JET_CHECK(std::sscanf(e.message.c_str(), "g=%llx:%llx;p=%u/%u;%n", &domain, &serial,
                                  &index, &count, &used) == 4);
            JET_CHECK(domain == witness.contextDomain && serial && serial <= witness.contextCount &&
                      count && count <= 16 && index < count && used > 0 && used <= 47 &&
                      e.critical);
            auto& slot = parts[serial - 1][index];
            JET_CHECK(slot.empty() && (!counts[serial - 1] || counts[serial - 1] == count));
            counts[serial - 1] = count;
            slot = e.message.c_str() + used;
            JET_CHECK(slot.size() <= 48);
        }
    for (unsigned group = 0; group < witness.contextCount; ++group) {
        std::string joined;
        JET_CHECK(counts[group]);
        for (unsigned part = 0; part < counts[group]; ++part) {
            JET_CHECK(!parts[group][part].empty());
            joined += parts[group][part];
        }
        JET_CHECK(joined == witness.contexts[group].data());
    }
    const auto retained = runtime.Diagnostics().Retention();
    std::printf("Probe retention: critical=%u accepted=%llu dropped=%llu truncated=%llu\n",
                critical, (unsigned long long)retained.criticalAccepted,
                (unsigned long long)retained.criticalDropped,
                (unsigned long long)retained.criticalTruncated);
    JET_CHECK(critical > 500 && !retained.Inconclusive());
    JET_CHECK(runtime.FinalizeShutdown() && runtime.Objects().AliveCount() == 0);
}
JET_TEST("Sandbox factory rejects conflicting opt in probes before borrowing the catalog") {
    EngineRuntime::SourceBootOptions boot;
    boot.componentProbe = boot.resourceProbe = true;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(boot, source).Code() ==
                  Core::RuntimeResultCode::InvalidArgument &&
              !source);
}
