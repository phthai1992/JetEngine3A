#include "SandboxLevelStreamingApplication.h"
#include "LevelStartupFixture.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "NullRenderBackend.h"
#include <vector>
#include <cstring>
#include <cstdio>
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
struct AdditiveWitness final : EngineRuntime::IGameDiagnosticSink {
    std::vector<std::string> events;
    void Record(const char* stage, const char* text) noexcept override {
        try {
            events.push_back(std::string(stage ? stage : "") + ";" + (text ? text : ""));
        } catch (...) {
        }
    }
    unsigned Count(const std::string& text, const std::string& extra = "") const {
        unsigned n = 0;
        for (auto& e : events)
            if (e.find(text) != std::string::npos && e.find(extra) != std::string::npos)
                ++n;
        return n;
    }
    std::uint64_t Value(const char* action, const char* key) const {
        for (auto& e : events)
            if (e.find(std::string("action=") + action + ";") != std::string::npos) {
                auto start = e.find(key);
                if (start != std::string::npos)
                    return std::stoull(e.substr(start + std::strlen(key)));
            }
        return 0;
    }
    std::string Player(const char* action) const {
        for (auto& e : events)
            if (e.find(std::string("action=") + action + ";") != std::string::npos) {
                auto start = e.find("player=");
                auto end = e.find(';', start);
                return e.substr(start, end - start);
            }
        return {};
    }
};
JET_TEST(
    "Sandbox real profile keeps Common Player state across authored RoomB load RoomA dynamic unload and fresh reload") {
    Tests::FixtureLevelRecords content("Sandbox");
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(content.boot, source));
    Tests::CookedFixtureSource bytes;
    Tests::NullRenderBackend graphics;
    AdditiveWitness witness;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 19300,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &content.descriptor, {}, &witness));
    JET_CHECK(runtime.Initialize({}));
    for (unsigned i = 0;
         i < 128 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    auto* world = runtime.CurrentWorld();
    JET_CHECK(world);
    auto id = world->Id();
    auto generation = world->Generation();
    auto press = [&](Application::InputButton button) {
        Application::InputSnapshot input;
        input.pressed = Application::ToInputButtonMask(button);
        JET_CHECK(runtime.Tick(.01, input));
    };
    auto advance = [&] {
        for (unsigned i = 0; i < 40; ++i)
            JET_CHECK(runtime.Tick(.01, {}));
    };
    press(Application::InputButton::Space);
    advance();
    JET_CHECK(witness.Count("Sandbox.Saved.Ready;room_b") == 1);
    JET_CHECK(world->AliveEntityCount() == 4);
    JET_CHECK(runtime.CurrentWorld() == world && world->Id() == id &&
              world->Generation() == generation && world->TimeSeconds() > .4);
    press(Application::InputButton::Down);
    advance();
    JET_CHECK(world->AliveEntityCount() == 3 && runtime.Objects().AliveCount() == 6);
    JET_CHECK(witness.Count("Sandbox.Saved.Closing;room_a") == 1);
    press(Application::InputButton::Up);
    advance();
    JET_CHECK(witness.Count("Sandbox.Saved.Ready;room_a") == 2 && world->AliveEntityCount() == 4);
    JET_CHECK(!witness.Player("load_b").empty());
    JET_CHECK(witness.Player("load_b") == witness.Player("unload_a") &&
              witness.Player("load_b") == witness.Player("reload_a"));
    JET_CHECK(witness.Count("Sandbox.Additive;", "code=0") == 3);
    JET_CHECK(witness.Value("reload_a", "score=") > witness.Value("load_b", "score=") &&
              witness.Value("load_b", "score=") > 0);
    RenderBackend::RenderSurfaceDesc surface;
    surface.width = 640;
    surface.height = 480;
    surface.generation = 1;
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surface));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(runtime.LastExtractedItemCount() == 2);
    press(Application::InputButton::Left);
    advance();
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(runtime.LastExtractedItemCount() == 2);
    press(Application::InputButton::Right);
    advance();
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(runtime.LastExtractedItemCount() == 0);
    JET_CHECK(witness.Count("Sandbox.Saved.Ready;persistent") == 1);
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(runtime.Objects().AliveCount() == 0);
}
}

JET_TEST(
    "Sandbox saved World travel validates destination while old content survives and admits later additive work") {
    using namespace JetEngine;
    Tests::FixtureLevelRecords content("Sandbox"), alternate("Sandbox", "Alternate");
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(content.boot, source));
    Tests::CookedFixtureSource bytes;
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 19700,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &content.descriptor));
    JET_CHECK(runtime.Initialize({}));
    for (unsigned i = 0;
         i < 128 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld());
    auto old = runtime.CurrentWorld()->Id();
    EngineRuntime::LevelRequestReceipt travel;
    JET_CHECK(runtime.RequestOpenWorld(alternate.boot.world, travel));
    JET_CHECK(runtime.CurrentWorld()->Id() == old);
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld()->Id() == old);
    for (unsigned i = 0; i < 128 && runtime.CurrentWorld()->Id() == old; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld()->Id() != old);
    EngineRuntime::LevelOperationStatus status;
    JET_CHECK(runtime.LevelStatus(travel.operation, status));
    JET_CHECK(status.state == EngineRuntime::ContentOperationState::Succeeded);
    EngineRuntime::LevelRequestReceipt room;
    JET_CHECK(runtime.RequestLevel(1, EngineRuntime::LevelTarget::Active, room));
    for (unsigned i = 0; i < 64; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.LevelStatus(room.operation, status));
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Active &&
              status.state == EngineRuntime::ContentOperationState::Succeeded);
    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST(
    "Sandbox streams an included undeclared entry without its opening settings then opens it as a fresh main") {
    using namespace JetEngine;
    Tests::FixtureLevelRecords content("Sandbox", "Main", "LevelRootEmpty"),
        alternate("Sandbox", "Main", "LevelRootAlternate");
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(Sandbox::CreateSandboxLevelStreamingApplication(content.boot, source));
    Tests::CookedFixtureSource bytes;
    Tests::NullRenderBackend graphics;
    AdditiveWitness witness;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 24160,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &content.descriptor, {}, &witness));
    JET_CHECK(runtime.Initialize({}));
    for (unsigned i = 0;
         i < 128 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld() && runtime.CurrentWorld()->AliveEntityCount() == 1);
    const auto old = runtime.CurrentWorld()->Id();
    const auto session = runtime.SessionGeneration();
    auto player = witness.Player("bind_main");
    JET_CHECK(!player.empty());
    unsigned long long domain = 0;
    unsigned index = 0, generation = 0;
    JET_CHECK(std::sscanf(player.c_str(), "player=%llu:%u:%u", &domain, &index, &generation) == 3);
    ObjectRuntime::ObjectId oldObject{domain, index, generation};
    JET_CHECK(runtime.Objects().Resolve(oldObject));
    EngineRuntime::LevelRequestReceipt load;
    JET_CHECK(
        runtime.RequestStreamLevel(alternate.boot.level, EngineRuntime::LevelTarget::Active, load));
    for (unsigned i = 0; i < 64; ++i) {
        JET_CHECK(runtime.Tick(.01, {}));
        EngineRuntime::LevelOperationStatus status;
        JET_CHECK(runtime.LevelStatus(load.operation, status));
        if (status.state == EngineRuntime::ContentOperationState::Succeeded)
            break;
        JET_CHECK(status.state != EngineRuntime::ContentOperationState::Failed);
    }
    JET_CHECK(runtime.CurrentWorld()->Id() == old &&
              runtime.CurrentWorld()->AliveEntityCount() == 2 &&
              runtime.Objects().Resolve(oldObject));
    RenderBackend::RenderSurfaceDesc surface;
    surface.width = 640;
    surface.height = 480;
    surface.generation = 1;
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surface) &&
              runtime.RenderFrame());
    JET_CHECK(runtime.LastExtractedItemCount() ==
              0); // Streamed viewpoint and initial RoomB were not applied.
    EngineRuntime::LevelRequestReceipt opened;
    JET_CHECK(runtime.RequestOpenLevel(alternate.boot.level, opened));
    for (unsigned i = 0; i < 128; ++i) {
        JET_CHECK(runtime.Tick(0, {}));
        EngineRuntime::LevelOperationStatus status;
        JET_CHECK(runtime.LevelStatus(opened.operation, status));
        if (status.state == EngineRuntime::ContentOperationState::Succeeded)
            break;
        JET_CHECK(status.state != EngineRuntime::ContentOperationState::Failed);
    }
    JET_CHECK(runtime.CurrentWorld() && runtime.CurrentWorld()->Id() != old &&
              runtime.CurrentWorld()->AliveEntityCount() == 3 &&
              runtime.SessionGeneration() == session);
    JET_CHECK(!runtime.Objects().Resolve(oldObject));
    EngineRuntime::LevelOperationStatus history;
    JET_CHECK(runtime.LevelStatus(load.operation, history) &&
              history.state == EngineRuntime::ContentOperationState::Succeeded &&
              history.operation.world == old.Value());
    JET_CHECK(runtime.RenderFrame() && runtime.LastExtractedItemCount() == 1);
    EngineRuntime::LevelRequestReceipt same;
    JET_CHECK(runtime.RequestStreamLevel(alternate.boot.level, EngineRuntime::LevelTarget::Active,
                                         same) &&
              same.disposition == EngineRuntime::LevelRequestDisposition::AlreadyAtTarget);
    JET_CHECK(!runtime.RequestStreamLevel(alternate.boot.level,
                                          EngineRuntime::LevelTarget::Unloaded, same));
    JET_CHECK(runtime.FinalizeShutdown() && runtime.Objects().AliveCount() == 0);
}