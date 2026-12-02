#include "SandboxLevelStreamingApplication.h"
#include "LevelStartupFixture.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "RenderSceneBuilder.h"
#include <vector>
#include <cstring>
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
struct PreloadWitness final : EngineRuntime::IGameDiagnosticSink {
    std::vector<std::string> events;
    void Record(const char* stage, const char* text) noexcept override {
        try {
            events.push_back(std::string(stage ? stage : "") + ";" + (text ? text : ""));
        } catch (...) {
        }
    }
    unsigned Count(const char* text) const {
        unsigned n = 0;
        for (const auto& e : events)
            if (e.find(text) != std::string::npos)
                ++n;
        return n;
    }
    std::uint64_t Closed(const char* key) const {
        for (const auto& e : events)
            if (e.find("Play.Census;event=Closed;") != std::string::npos) {
                auto p = e.find(key);
                if (p != std::string::npos)
                    return std::stoull(e.substr(p + std::strlen(key)));
            }
        return UINT64_MAX;
    }
};
void VerifySandboxPreload(bool direct) {
    Tests::FixtureLevelRecords content("Sandbox", direct ? "Main" : "Default",
                                       direct ? "LevelRoot" : "");
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(content.boot, source));
    Tests::CookedFixtureSource bytes;
    Tests::NullRenderBackend graphics;
    PreloadWitness witness;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 19920,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &content.descriptor, {}, &witness));
    JET_CHECK(runtime.Initialize({}));
    std::uint64_t updates = 0;
    auto tick = [&](Application::InputSnapshot input = Application::InputSnapshot{}) {
        JET_CHECK(runtime.Tick(.01, input));
        if (runtime.CurrentWorld())
            updates += runtime.Objects().AliveCount() / 2 - 1;
    };
    for (unsigned i = 0;
         i < 128 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing; ++i)
        tick();
    auto* world = runtime.CurrentWorld();
    JET_CHECK(world);
    auto worldId = world->Id();
    auto press = [&](Application::InputButton key) {
        Application::InputSnapshot input;
        input.pressed = Application::ToInputButtonMask(key);
        tick(input);
    };
    auto advance = [&] {
        for (unsigned i = 0; i < 40; ++i)
            tick();
    };
    auto count = [&] {
        RenderCore::RenderScene scene;
        RenderCore::RenderSceneBuilder builder(scene);
        builder.Begin();
        world->ExtractRenderScene(builder);
        return scene.items.size();
    };
    EngineRuntime::LevelOperationStatus status;
    Asset::AssetId target;
    JET_CHECK(Asset::TryParseAssetId("138791a3-fef3-4c04-8e3a-0a46b0bcf911", target));
    auto observe = [&] {
        return direct ? runtime.StreamLevelStatus(target, status) : runtime.LevelStatus(2, status);
    };
    const auto setups = witness.Count("Sandbox.Saved.Setup;"),
               ready = witness.Count("Sandbox.Saved.Ready;");
    // Cancel before IO/data preparation finishes, then prepare a fresh attempt.
    press(Application::InputButton::W);
    press(Application::InputButton::S);
    advance();
    JET_CHECK(observe());
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Unloaded);
    press(Application::InputButton::W);
    advance();
    JET_CHECK(observe());
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded &&
              status.state == EngineRuntime::ContentOperationState::Succeeded);
    JET_CHECK(runtime.Objects().AliveCount() == 6 && world->AliveEntityCount() == 3 &&
              count() == 1 && witness.Count("Sandbox.Saved.Setup;room_b") == 0 &&
              witness.Count("Sandbox.Saved.Ready;room_b") == 0);
    JET_CHECK(witness.Count("Sandbox.Saved.Setup;") == setups &&
              witness.Count("Sandbox.Saved.Ready;") == ready &&
              witness.Count("Sandbox.Saved.Closing;") == 0);
    JET_CHECK(runtime.ContentResources().memory.planCurrent > 0);
    press(Application::InputButton::S);
    advance();
    JET_CHECK(runtime.ContentResources().memory.planCurrent == 0);
    JET_CHECK(witness.Count("Sandbox.Saved.Closing;room_b") == 0 &&
              runtime.Objects().AliveCount() == 6);
    press(Application::InputButton::W);
    advance();
    auto retained = runtime.ContentResources().memory.planCurrent;
    JET_CHECK(retained > 0);
    press(Application::InputButton::Space);
    press(Application::InputButton::W);
    advance();
    JET_CHECK(observe());
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Active &&
              runtime.ContentResources().memory.planCurrent == 0 && count() == 2 &&
              runtime.Objects().AliveCount() == 8);
    JET_CHECK(witness.Count("Sandbox.Saved.Setup;") == setups + 1 &&
              witness.Count("Sandbox.Saved.Ready;") == ready + 1);
    press(Application::InputButton::W);
    advance();
    JET_CHECK(observe() && status.actual == EngineRuntime::LevelActualState::Active &&
              witness.Count("Sandbox.Saved.Setup;") == setups + 1);
    press(Application::InputButton::A);
    JET_CHECK(count() == 2);
    tick();
    JET_CHECK(count() == 1);
    for (int i = 0; i < 12; ++i)
        tick();
    JET_CHECK(count() == 1 && runtime.Objects().AliveCount() == 8);
    press(Application::InputButton::D);
    JET_CHECK(count() == 1);
    tick();
    JET_CHECK(count() == 2 && runtime.CurrentWorld()->Id() == worldId);
    JET_CHECK(witness.Count("Sandbox.Saved.Closing;room_b") == 0);
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(witness.Closed("prepare=") == 4 && witness.Closed("start=") == 4 &&
              witness.Closed("stop=") == 4 && witness.Closed("release=") == 4);
    JET_CHECK(witness.Closed("update=") == updates);
}
JET_TEST(
    "Sandbox real codecs preload cancel discard activate and hide preserve exact population hooks and updates") {
    VerifySandboxPreload(false);
}
JET_TEST(
    "Sandbox Level-root manager preload discard activate and presentation preserve exact lifecycle and updates") {
    VerifySandboxPreload(true);
}
}
