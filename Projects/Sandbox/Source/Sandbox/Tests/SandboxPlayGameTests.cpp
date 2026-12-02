#include "SandboxPlayApplication.h"
#include "TestFramework.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "NullRenderBackend.h"
#include "CookedFixtureSource.h"
#include <string>
#include <vector>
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

namespace {
using namespace JetEngine;
struct SandboxManagedWitness final : EngineRuntime::IGameDiagnosticSink {
    std::vector<std::string> entries;
    void Record(const char* stage, const char* message) noexcept override {
        try {
            if (stage && message)
                entries.emplace_back(std::string(stage) + ";" + message);
        } catch (...) {
        }
    }
    bool Contains(const char* text) const {
        for (const auto& entry : entries)
            if (entry.find(text) != std::string::npos)
                return true;
        return false;
    }
};
JET_TEST(
    "Sandbox managed source runs full scene input time and plain manager through the public entry") {
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(Sandbox::CreateSandboxPlayApplication(source));
    JET_CHECK(source != nullptr);
    Tests::CookedFixtureSource bytes;
    Tests::FixtureProjectRecords content("Sandbox");
    Tests::NullRenderBackend graphics;
    SandboxManagedWitness witness;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 2001,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &content.descriptor, {}, &witness));
    JET_CHECK(runtime.Initialize({}));
    RenderBackend::RenderSurfaceDesc surface;
    surface.width = 640;
    surface.height = 480;
    surface.generation = 1;
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surface));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(runtime.LastExtractedItemCount() == 194);
    JET_CHECK(runtime.RequestOpenWorld({"ImmediateManagedReplacement"}));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(witness.Contains("result=ScopeExpired"));
    Application::InputSnapshot input;
    input.sampleSequence = 1;
    input.focused = true;
    JET_CHECK(runtime.Tick(0.25, input));
    input.sampleSequence = 2;
    input.down = Application::ToInputButtonMask(Application::InputButton::W);
    JET_CHECK(runtime.Tick(0.25, input));
    input.sampleSequence = 3;
    JET_CHECK(runtime.Tick(0.25, input));
    input.sampleSequence = 4;
    JET_CHECK(runtime.Tick(0.25, input));
    JET_CHECK(witness.Contains("Play.Motion;project=Sandbox;role=input") &&
              witness.Contains("role=time"));
    JET_CHECK(witness.Contains("Play.Manager;project=Sandbox") &&
              witness.Contains("result=Removed") && witness.Contains("result=Expired"));
    JET_CHECK(witness.Contains("input=2") && witness.Contains("moved=1"));
    JET_CHECK(runtime.FinalizeShutdown());
}
}
