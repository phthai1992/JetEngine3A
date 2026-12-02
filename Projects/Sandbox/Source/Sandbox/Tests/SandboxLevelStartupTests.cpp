#include "SandboxLevelStreamingApplication.h"
#include "LevelStartupFixture.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "NullRenderBackend.h"
#include <vector>
#include <cmath>
#include "RenderSceneBuilder.h"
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
struct SandboxSavedWitness final : EngineRuntime::IGameDiagnosticSink {
    std::vector<std::string> events;
    void Record(const char* stage, const char* text) noexcept override {
        try {
            events.push_back(std::string(stage ? stage : "") + ";" + (text ? text : ""));
        } catch (...) {
        }
    }
    unsigned Count(const char* fragment) const {
        unsigned n = 0;
        for (auto& e : events)
            if (e.find(fragment) != std::string::npos)
                ++n;
        return n;
    }
};
JET_TEST(
    "Sandbox starts saved Common and RoomA and selects included alternate without a procedural fallback") {
    for (const auto* selection : {"Default", "Alternate"}) {
        Tests::FixtureLevelRecords content("Sandbox", selection);
        Core::Owned<EngineRuntime::IGameInstanceSource> source;
        JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(content.boot, source));
        Tests::CookedFixtureSource bytes;
        Tests::NullRenderBackend graphics;
        SandboxSavedWitness witness;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 16000,
                                             EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                             &content.descriptor, {}, &witness));
        JET_CHECK(runtime.Initialize({}));
        JET_CHECK(!runtime.CurrentWorld());
        for (unsigned frame = 0; frame < 128 && runtime.GetStartupStatus().state ==
                                                    EngineRuntime::StartupState::Preparing;
             ++frame)
            JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Ready);
        JET_CHECK(runtime.CurrentWorld());
        JET_CHECK(runtime.CurrentWorld()->AliveEntityCount() == 3);
        JET_CHECK(witness.Count("Sandbox.Saved.Ready;persistent") == 1);
        JET_CHECK(witness.Count(std::string(selection) == "Default"
                                    ? "Sandbox.Saved.Ready;room_a"
                                    : "Sandbox.Saved.Ready;room_b") == 1);
        RenderBackend::RenderSurfaceDesc surface;
        surface.width = 640;
        surface.height = 480;
        surface.generation = 1;
        JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surface));
        JET_CHECK(runtime.RenderFrame());
        JET_CHECK(runtime.LastExtractedItemCount() == 1);
        JET_CHECK(runtime.Tick(.02, {}));
        if (std::string(selection) == "Default") {
            RenderCore::RenderScene scene;
            RenderCore::RenderSceneBuilder builder(scene);
            builder.Begin();
            runtime.CurrentWorld()->ExtractRenderScene(builder);
            JET_CHECK(scene.items.size() == 1);
            JET_CHECK(std::abs(static_cast<float>(scene.items[0].world.Elem(3, 2)) + 3.0f) <
                      .00001f);
            JET_CHECK(std::abs(static_cast<float>(scene.items[0].world.Elem(3, 0)) - .015f) <
                      .00001f);
        }
        JET_CHECK(runtime.FinalizeShutdown());
        JET_CHECK(runtime.Objects().AliveCount() == 0);
    }
}
JET_TEST("Sandbox missing configured World fails worldless before object construction") {
    Tests::FixtureLevelRecords content("Sandbox");
    content.boot.world.bytes[0] ^= 0x80;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(content.boot, source));
    Tests::CookedFixtureSource bytes;
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 16001,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &content.descriptor));
    JET_CHECK(runtime.Initialize({}));
    for (unsigned i = 0; i < 8; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(!runtime.CurrentWorld());
    JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Failed);
    JET_CHECK(runtime.Objects().AliveCount() == 0);
    JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST("Sandbox real codec rejects bad constructor configuration before any initial population") {
    Tests::FixtureLevelRecords content("Sandbox", "Default", "InvalidConfig");
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(content.boot, source));
    Tests::CookedFixtureSource bytes;
    Tests::NullRenderBackend graphics;
    SandboxSavedWitness witness;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 16002,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &content.descriptor, {}, &witness));
    JET_CHECK(runtime.Initialize({}));
    for (unsigned i = 0;
         i < 128 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Failed);
    JET_CHECK(runtime.GetStartupStatus().code == Core::RuntimeResultCode::DataInvalid);
    JET_CHECK(!runtime.CurrentWorld() && runtime.Objects().AliveCount() == 0);
    JET_CHECK(witness.Count("Sandbox.Saved.Setup") == 0);
    for (unsigned i = 0; i < 4; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.FinalizeShutdown());
}

}

JET_TEST(
    "Sandbox direct main Level startup uses saved selection empty roots and no World identity") {
    for (const auto* flavor : {"LevelRoot", "LevelRootAlternate", "LevelRootEmpty"}) {
        Tests::FixtureLevelRecords content("Sandbox", "Main", flavor);
        Core::Owned<EngineRuntime::IGameInstanceSource> source;
        JET_CHECK(content.boot.rootKind == EngineRuntime::ContentRootKind::LevelDocument &&
                  !content.boot.world.IsValid());
        for (const auto& file : content.descriptor.Files())
            JET_CHECK(file.payload.kind != Asset::AssetKind::WorldDocument);
        JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(content.boot, source));
        Tests::CookedFixtureSource bytes;
        Tests::NullRenderBackend graphics;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 23600,
                                             EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                             &content.descriptor));
        JET_CHECK(runtime.Initialize({}));
        JET_CHECK(!runtime.CurrentWorld());
        for (unsigned i = 0;
             i < 128 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing;
             ++i)
            JET_CHECK(runtime.Tick(0, {}));
        const auto status = runtime.GetStartupStatus();
        JET_CHECK(status.state == EngineRuntime::StartupState::Ready &&
                  status.level == content.boot.level && !status.world.IsValid());
        JET_CHECK(runtime.CurrentWorld());
        // Each real game explicitly creates its own nonvisual player in setup.
        // Empty saved content adds no population or fabricated camera.
        const bool empty = std::string(flavor) == "LevelRootEmpty";
        JET_CHECK(runtime.CurrentWorld()->AliveEntityCount() == (empty ? 1u : 3u));
        RenderBackend::RenderSurfaceDesc surface;
        surface.width = 640;
        surface.height = 480;
        surface.generation = 1;
        JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surface));
        JET_CHECK(runtime.RenderFrame());
        JET_CHECK(runtime.LastExtractedItemCount() == (empty ? 0u : 1u));
        JET_CHECK(runtime.FinalizeShutdown());
        JET_CHECK(runtime.Objects().AliveCount() == 0);
    }
}
JET_TEST(
    "Sandbox Level root excluded defaults and invalid required codec leave a safe worldless session") {
    for (unsigned mode = 0; mode < 2; ++mode) {
        Tests::FixtureLevelRecords content("Sandbox", "Main",
                                           mode ? "LevelRootInvalidConfig" : "LevelRoot");
        if (!mode)
            content.boot.level.bytes[0] ^= 0x80;
        Core::Owned<EngineRuntime::IGameInstanceSource> source;
        JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(content.boot, source));
        Tests::CookedFixtureSource bytes;
        Tests::NullRenderBackend graphics;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 23601 + mode,
                                             EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                             &content.descriptor));
        JET_CHECK(runtime.Initialize({}));
        for (unsigned i = 0;
             i < 128 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing;
             ++i)
            JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Failed &&
                  !runtime.CurrentWorld() && runtime.Objects().AliveCount() == 0);
        for (unsigned i = 0; i < 3; ++i)
            JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(runtime.FinalizeShutdown());
    }
}

JET_TEST(
    "Sandbox direct root travel same-main restart and initial-additive-as-main preserve the real session") {
    Tests::FixtureLevelRecords content("Sandbox", "Main", "LevelRoot");
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(content.boot, source));
    Tests::CookedFixtureSource bytes;
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 24020,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &content.descriptor));
    JET_CHECK(runtime.Initialize({}));
    for (unsigned i = 0;
         i < 128 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld());
    auto old = runtime.CurrentWorld()->Id();
    auto domain = runtime.SessionGeneration();
    for (unsigned mode = 0; mode < 2; ++mode) {
        auto target = content.boot.level;
        if (mode) {
            for (const auto& file : content.descriptor.Files())
                if (file.payload.kind == Asset::AssetKind::LevelDocument &&
                    file.payload.id != content.boot.level) {
                    target = file.payload.id;
                    break;
                }
        }
        EngineRuntime::LevelRequestReceipt receipt;
        JET_CHECK(runtime.RequestOpenLevel(target, receipt));
        for (unsigned i = 0; i < 128; ++i) {
            JET_CHECK(runtime.Tick(0, {}));
            EngineRuntime::LevelOperationStatus status;
            JET_CHECK(runtime.LevelStatus(receipt.operation, status));
            if (status.state == EngineRuntime::ContentOperationState::Succeeded)
                break;
        }
        JET_CHECK(runtime.CurrentWorld() && runtime.CurrentWorld()->Id() != old &&
                  runtime.GetStartupStatus().level == target);
        JET_CHECK(runtime.SessionGeneration() == domain);
        old = runtime.CurrentWorld()->Id();
    }
    JET_CHECK(runtime.FinalizeShutdown() && runtime.Objects().AliveCount() == 0);
}
JET_TEST(
    "Sandbox documented starter opens its sole Level with no World wrapper or extra Common asset") {
    Tests::FixtureLevelRecords content("Sandbox", "Main", "LevelRootStarter");
    unsigned levels = 0, worlds = 0;
    for (const auto& f : content.descriptor.Files()) {
        levels += f.payload.kind == Asset::AssetKind::LevelDocument;
        worlds += f.payload.kind == Asset::AssetKind::WorldDocument;
    }
    JET_CHECK(levels == 1 && worlds == 0);
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(content.boot, source));
    Tests::CookedFixtureSource bytes;
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 24400,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &content.descriptor));
    JET_CHECK(runtime.Initialize({}));
    for (unsigned i = 0;
         i < 128 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Ready &&
              runtime.Objects().AliveCount() == 6);
    RenderBackend::RenderSurfaceDesc surface;
    surface.width = 640;
    surface.height = 480;
    surface.generation = 1;
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surface) &&
              runtime.RenderFrame() && runtime.LastExtractedItemCount() == 1);
    JET_CHECK(runtime.FinalizeShutdown());
}
