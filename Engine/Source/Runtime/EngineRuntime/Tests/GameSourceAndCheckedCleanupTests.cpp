#include "TestFramework.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "GameContentStatus.h"
#include "NullRenderBackend.h"
#include <stdexcept>
#include <cstdlib>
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
namespace Runtime = JetEngine::EngineRuntime;
using namespace Runtime;
Core::RuntimeResult Failure(const char* stage) {
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, stage,
                                        "Injected author failure.");
}
struct Observation {
    int creates = 0, init = 0, opens = 0, ready = 0, ticks = 0, closes = 0, shutdown = 0,
        destroyed = 0;
    int sourceMode = 0;
    bool failReady = false, throwReady = false, closeReady = true, failClose = false,
         throwClose = false;
    bool shutdownReady = true, failShutdown = false, throwShutdown = false;
    bool throwOpening = false, failTick = false, closingEntityAlive = false,
         requestFromReady = false, requestAccepted = false;
    bool playing = false, unpublished = false, domainMatches = false, finalPlacement = false;
    WorldCloseReason reason = WorldCloseReason::Replaced;
    ObjectRuntime::ObjectCloseAccess closeAccess{};
    ObjectRuntime::ObjectId ordinary{};
    std::vector<int> events;
};
class Ordinary final : public ObjectRuntime::Object {
public:
    Ordinary() = default;
};
class Game final : public IGameInstance {
public:
    explicit Game(Observation& o) : o_(o) {
    }
    ~Game() override {
        ++o_.destroyed;
    }
    Core::RuntimeResult OnInit(const GameInstanceContext& context) override {
        ++o_.init;
        engine_ = &context.engine;
        const auto id = engine_->Objects().Create<Ordinary>();
        o_.ordinary = id;
        o_.domainMatches =
            context.objectDomain != 0 && context.objectDomain == id.domain && context.diagnostics;
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc d;
        d.name = "SourceStart";
        return d;
    }
    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        ++o_.opens;
        o_.events.push_back(1);
        entity_ = world.CreateEntity();
        if (o_.throwOpening)
            throw std::runtime_error("opening injection");
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnWorldReady(World::World& world) override {
        ++o_.ready;
        o_.events.push_back(2);
        o_.playing = world.Phase() == World::WorldPhase::Playing;
        o_.unpublished = engine_->CurrentWorld() == nullptr;
        if (o_.requestFromReady) {
            World::WorldDesc next;
            next.name = "CandidateRequest";
            o_.requestAccepted = engine_->RequestOpenWorld(next).Succeeded();
        }
        if (o_.throwReady)
            throw std::runtime_error("ready injection");
        if (o_.failReady)
            return Failure("Ready.Injected");
        auto local = Math::Transform::Identity();
        local.translation = Math::Vec3(7, 0, 0);
        (void)world.SetLocalTransform(entity_, local);
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnTick(const GameUpdateContext& context) override {
        ++o_.ticks;
        auto matrix = Math::Mat4::Identity();
        if (o_.failTick) {
            (void)engine_->Objects().Destroy(o_.ordinary);
            return Failure("Tick.Injected");
        }
        o_.finalPlacement = context.world && context.world->GetWorldMatrix(entity_, matrix) &&
                            static_cast<float>(matrix.Elem(3, 0)) == 7;
        return Core::RuntimeResult::Success();
    }
    GameCleanupResult OnWorldClosing(World::World& world,
                                            ObjectRuntime::ObjectCloseAccess access,
                                            WorldCloseReason reason) override {
        ++o_.closes;
        o_.reason = reason;
        o_.closeAccess = access;
        o_.events.push_back(3);
        o_.closingEntityAlive = world.IsAlive(entity_);
        if (o_.throwClose)
            throw std::runtime_error("close injection");
        return {o_.failClose ? Failure("Close.Injected") : Core::RuntimeResult::Success(),
                o_.closeReady};
    }
    GameCleanupResult OnShutdown() override {
        ++o_.shutdown;
        o_.events.push_back(4);
        if (o_.throwShutdown)
            throw std::runtime_error("shutdown injection");
        return {o_.failShutdown ? Failure("Shutdown.Injected") : Core::RuntimeResult::Success(),
                o_.shutdownReady};
    }

private:
    Observation& o_;
    Runtime::EngineRuntime* engine_ = nullptr;
    World::EntityId entity_{};
};
class Source final : public IGameInstanceSource {
public:
    explicit Source(Observation& o) : o_(o) {
    }
    Core::RuntimeResult Create(GameInstancePtr& out) override {
        ++o_.creates;
        if (o_.sourceMode == 1)
            return Core::RuntimeResult::Success(); // invalid null success
        if (o_.sourceMode == 2)
            throw std::runtime_error("source injection");
        out = std::make_unique<Game>(o_);
        if (o_.sourceMode == 3)
            return Failure("Source.FailedOutput");
        if (o_.sourceMode == 4)
            throw std::runtime_error("source provisional output injection");
        return Core::RuntimeResult::Success();
    }

private:
    Observation& o_;
};
// Restore injected protection before Runtime's destructor even if an assertion
// throws. An intentional red test must not terminate the whole native suite.
struct RestoreSafety {
    Observation& o;
    ~RestoreSafety() {
        o.closeReady = true;
        o.shutdownReady = true;
        o.throwClose = false;
        o.throwShutdown = false;
    }
};
}

JET_TEST("Application source creates one adapter with actual domain and ready before publication") {
    Observation o;
    Source source(o);
    Tests::NullRenderBackend graphics;
    Runtime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 910));
    RestoreSafety restore{o};
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(o.creates == 1 && o.init == 1 && o.opens == 1 && o.ready == 1);
    JET_CHECK(o.domainMatches && o.playing && o.unpublished);
    JET_CHECK(o.events == std::vector<int>({1, 2}));
    JET_CHECK(runtime.Tick(0.01, {}));
    JET_CHECK(o.finalPlacement);
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(o.shutdown == 1 && o.destroyed == 1);
    JET_CHECK(!o.closeAccess.IsActive());
}
JET_TEST("Default checked seats delegate each legacy callback exactly once") {
    struct Legacy final : IGameInstance {
        int closes = 0, shutdown = 0;
        Core::RuntimeResult OnInit(const GameInstanceContext&) override {
            return Core::RuntimeResult::Success();
        }
        World::WorldDesc StartupWorld() const override {
            return {};
        }
        Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&,
                                           Asset::AssetAccess) override {
            return Core::RuntimeResult::Success();
        }
        GameCleanupResult OnWorldClosing(World::World&, ObjectRuntime::ObjectCloseAccess,
                                         WorldCloseReason) override {
            ++closes;
            return {};
        }
        GameCleanupResult OnShutdown() override {
            ++shutdown;
            return {};
        }
    } legacy;
    World::World world(World::WorldId{9811}, 1);
    JET_CHECK(legacy.OnWorldReady(world));
    const auto close = legacy.OnWorldClosing(world, {}, WorldCloseReason::SessionEnded);
    const auto shutdown = legacy.OnShutdown();
    JET_CHECK(close.result && close.releaseReady && shutdown.result && shutdown.releaseReady);
    JET_CHECK(legacy.closes == 1 && legacy.shutdown == 1);
}
JET_TEST("Source null success exception failure and provisional output never publish an adapter") {
    for (int mode = 1; mode <= 4; ++mode) {
        Observation o;
        o.sourceMode = mode;
        Source source(o);
        Tests::NullRenderBackend graphics;
        Runtime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 911 + mode));
        RestoreSafety restore{o};
        JET_CHECK(!runtime.Initialize({}));
        JET_CHECK(o.creates == 1 && o.init == 0 && runtime.CurrentWorld() == nullptr);
        JET_CHECK(o.destroyed == (mode >= 3 ? 1 : 0));
        JET_CHECK(runtime.FinalizeShutdown());
    }
}
JET_TEST("Failed or throwing ready rolls back the candidate with StartupFailed before any tick") {
    for (bool throwing : {false, true}) {
        Observation o;
        o.failReady = !throwing;
        o.throwReady = throwing;
        Source source(o);
        Tests::NullRenderBackend graphics;
        Runtime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 920));
        RestoreSafety restore{o};
        auto result = runtime.Initialize({});
        JET_CHECK(!result);
        JET_CHECK(o.ready == 1 && o.closes == 1 && o.reason == WorldCloseReason::StartupFailed &&
                  o.ticks == 0);
        JET_CHECK(runtime.CurrentWorld() == nullptr && o.shutdown == 1 && o.destroyed == 1);
        JET_CHECK(!o.closeAccess.IsActive());
        JET_CHECK(runtime.FinalizeShutdown());
    }
}
JET_TEST("Incomplete World close retains native ownership and rejects tick until a safe retry") {
    Observation o;
    Source source(o);
    Tests::NullRenderBackend graphics;
    Runtime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 930));
    RestoreSafety restore{o};
    JET_CHECK(runtime.Initialize({}));
    o.closeReady = false;
    JET_CHECK(!runtime.BeginShutdown());
    JET_CHECK(runtime.Session() == SessionState::ShuttingDown);
    JET_CHECK(runtime.Objects().AliveCount() == 1 && o.destroyed == 0);
    JET_CHECK(!runtime.Tick(0.01, {}) && runtime.CurrentWorld() == nullptr &&
              !o.closeAccess.IsActive());
    o.closeReady = true;
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(o.destroyed == 1);
}
JET_TEST(
    "Completed close error prevents replacement but permits safe shutdown with the error retained") {
    Observation o;
    Source source(o);
    Tests::NullRenderBackend graphics;
    Runtime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 940));
    RestoreSafety restore{o};
    JET_CHECK(runtime.Initialize({}));
    o.failClose = true;
    World::WorldDesc next;
    next.name = "ShouldNotPublish";
    JET_CHECK(runtime.RequestOpenWorld(next));
    JET_CHECK(!runtime.Tick(0.01, {}));
    JET_CHECK(o.opens == 1 && runtime.CurrentWorld() == nullptr);
    JET_CHECK(o.reason == WorldCloseReason::Replaced && !o.closeAccess.IsActive());
    auto result = runtime.FinalizeShutdown();
    JET_CHECK(!result);
    JET_CHECK(runtime.Session() == SessionState::Terminated);
}
JET_TEST("Checked shutdown reports completed errors through Terminated without replay") {
    Observation o;
    Source source(o);
    Tests::NullRenderBackend graphics;
    Runtime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 950));
    RestoreSafety restore{o};
    JET_CHECK(runtime.Initialize({}));
    o.failShutdown = true;
    auto result = runtime.FinalizeShutdown();
    JET_CHECK(!result && result.Stage() == "Shutdown.Injected");
    JET_CHECK(runtime.Session() == SessionState::Terminated && o.shutdown == 1 && o.destroyed == 1);
    JET_CHECK(!runtime.FinalizeShutdown() && o.shutdown == 1);
}
JET_TEST("Unsafe or throwing checked shutdown retains the adapter and native objects for retry") {
    for (bool throwing : {false, true}) {
        Observation o;
        Source source(o);
        Tests::NullRenderBackend graphics;
        Runtime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 960));
        RestoreSafety restore{o};
        JET_CHECK(runtime.Initialize({}));
        o.shutdownReady = false;
        o.throwShutdown = throwing;
        JET_CHECK(!runtime.FinalizeShutdown());
        JET_CHECK(runtime.Session() == SessionState::ShuttingDown);
        JET_CHECK(o.destroyed == 0 && runtime.Objects().AliveCount() == 1);
        o.shutdownReady = true;
        o.throwShutdown = false;
        auto retried = runtime.FinalizeShutdown();
        JET_CHECK(runtime.Session() == SessionState::Terminated && o.destroyed == 1);
        if (throwing)
            JET_CHECK(!retried);
        else
            JET_CHECK(retried);
    }
}

JET_TEST(
    "Failed ready retains an unsafe candidate and primary error until explicit checked shutdown") {
    Observation o;
    o.failReady = true;
    o.closeReady = false;
    Source source(o);
    Tests::NullRenderBackend graphics;
    Runtime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 970));
    RestoreSafety restore{o};
    auto opened = runtime.Initialize({});
    JET_CHECK(!opened && opened.Stage() == "Ready.Injected");
    JET_CHECK(runtime.Session() == SessionState::ShuttingDown && runtime.CurrentWorld() == nullptr);
    JET_CHECK(o.closes == 1 && o.shutdown == 0 && o.destroyed == 0 && o.closingEntityAlive);
    JET_CHECK(runtime.Objects().AliveCount() == 1 && !o.closeAccess.IsActive());
    JET_CHECK(!runtime.Tick(0.01, {}));
    o.closeReady = true;
    JET_CHECK(!runtime.FinalizeShutdown());
    JET_CHECK(runtime.Session() == SessionState::Terminated && o.shutdown == 1 && o.destroyed == 1);
}
JET_TEST(
    "Failed game tick returns before native flush and unsafe close preserves pending ownership") {
    Observation o;
    Source source(o);
    Tests::NullRenderBackend graphics;
    Runtime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 971));
    RestoreSafety restore{o};
    JET_CHECK(runtime.Initialize({}));
    o.failTick = true;
    JET_CHECK(!runtime.Tick(0.01, {}));
    JET_CHECK(runtime.Objects().AliveCount() == 1 && runtime.Objects().PendingDestroyCount() == 1);
    JET_CHECK(!runtime.CanRender());
    o.closeReady = false;
    JET_CHECK(!runtime.BeginShutdown());
    JET_CHECK(runtime.Objects().AliveCount() == 1 && runtime.Objects().PendingDestroyCount() == 1);
    o.closeReady = true;
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(runtime.Objects().AliveCount() == 0 && o.destroyed == 1);
}
JET_TEST(
    "Opening exceptions close the owned candidate and ready rollback discards its level request") {
    for (bool openingException : {false, true}) {
        Observation o;
        o.throwOpening = openingException;
        o.failReady = !openingException;
        o.requestFromReady = !openingException;
        Source source(o);
        Tests::NullRenderBackend graphics;
        Runtime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 972));
        RestoreSafety restore{o};
        JET_CHECK(!runtime.Initialize({}));
        JET_CHECK(o.closes == 1 && o.closingEntityAlive &&
                  o.reason == WorldCloseReason::StartupFailed && o.destroyed == 1);
        if (!openingException)
            JET_CHECK(o.requestAccepted);
        o.throwOpening = false;
        o.failReady = false;
        o.requestFromReady = false;
        JET_CHECK(runtime.Initialize({}));
        JET_CHECK(o.opens == 2);
        JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(o.opens == 2);
        JET_CHECK(runtime.FinalizeShutdown());
    }
}
JET_CHILD_PROBE("checked-world-cleanup-terminal") {
    std::set_terminate([] { std::_Exit(86); });
    Observation o;
    Source source(o);
    Tests::NullRenderBackend graphics;
    {
        Runtime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 980));
        if (!runtime.Initialize({}))
            std::_Exit(87);
        o.closeReady = false;
    }
    std::_Exit(88); // destructor must not free protected backing ownership
}
JET_CHILD_PROBE("checked-session-cleanup-terminal") {
    std::set_terminate([] { std::_Exit(86); });
    Observation o;
    Source source(o);
    Tests::NullRenderBackend graphics;
    {
        Runtime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 981));
        if (!runtime.Initialize({}))
            std::_Exit(87);
        o.shutdownReady = false;
    }
    std::_Exit(88);
}
JET_CHILD_PROBE("completed-cleanup-error-safe") {
    std::set_terminate([] { std::_Exit(86); });
    Observation o;
    Source source(o);
    Tests::NullRenderBackend graphics;
    {
        Runtime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 982));
        if (!runtime.Initialize({}))
            std::_Exit(87);
        o.failShutdown = true;
        if (runtime.FinalizeShutdown() || runtime.Session() != SessionState::Terminated)
            std::_Exit(88);
    }
}
