#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "TestFramework.h"
#include <stdexcept>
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
struct StartupProbe {
    int prepared = 0, opened = 0, ready = 0, ticks = 0, closed = 0, initialOpened = 0, failInit = 0;
    bool fail = false, levelRoot = false;
    unsigned populations = 1, failSlot = UINT32_MAX;
};
class DeferredProbe final : public EngineRuntime::IGameInstance, public EngineRuntime::IAdditiveLevelHost, public EngineRuntime::ILevelPreparationHost {
public:
    explicit DeferredProbe(StartupProbe& p) : probe(p) {
    }
    EngineRuntime::WorldStartupPolicy StartupPolicy() const noexcept override {
        return EngineRuntime::WorldStartupPolicy::Deferred;
    }
    EngineRuntime::SourceBootOptions StartupContent() const noexcept override {
        EngineRuntime::SourceBootOptions b;
        b.policy = StartupPolicy();
        if (probe.levelRoot) {
            b.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
            b.level.bytes[0] = 1;
        } else
            b.world.bytes[0] = 1;
        return b;
    }
    EngineRuntime::InitialLevelSet InitialLevels() const noexcept override {
        EngineRuntime::InitialLevelSet set;
        set.count = probe.populations;
        for (unsigned i = 0; i < set.count; ++i) {
            set.levels[i].required = true;
            set.levels[i].asset.bytes[0] = static_cast<std::uint8_t>(i + 1);
        }
        return set;
    }
    Core::RuntimeResult
    AdvanceOpeningPreparation(const EngineRuntime::ContentOpeningRequest& r,
                              Asset::AssetAccess access,
                              EngineRuntime::LevelOperationStatus& out) override {
        if (!probe.levelRoot)
            return AdvanceLevelPreparation(
                {r.operation, r.world, {}, EngineRuntime::LevelTarget::Active}, access, out);
        JET_CHECK(r.rootKind == EngineRuntime::ContentRootKind::LevelDocument &&
                  !r.world.IsValid() && r.level.bytes[0] == 1);
        return AdvanceLevelPreparation({}, access, out);
    }
    EngineRuntime::GameCleanupResult
    FinishOpeningPreparation(const EngineRuntime::ContentOpeningRequest&, bool) override {
        return {};
    }
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override {
        if (probe.failInit == 2)
            throw std::runtime_error("Deferred init failure");
        return probe.failInit
                   ? Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                  "Probe.Init", "Initialization failed",
                                                  Core::RuntimeResultSeverity::Recoverable)
                   : Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc d;
        d.name = "Prepared";
        return d;
    }
    Core::RuntimeResult AdvanceLevelPreparation(const EngineRuntime::LevelPreparationRequest&,
                                                Asset::AssetAccess,
                                                EngineRuntime::LevelOperationStatus& out) override {
        ++probe.prepared;
        if (probe.fail)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                "Probe.Preflight", "Required Level invalid.",
                                                Core::RuntimeResultSeverity::Recoverable);
        out.actual = probe.prepared < 3 ? EngineRuntime::LevelActualState::Loading
                                        : EngineRuntime::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        ++probe.opened;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnInitialLevelOpening(World::World&, World::LevelId,
                                              std::uint32_t slot) override {
        ++probe.initialOpened;
        return slot == probe.failSlot
                   ? Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                  "Probe.Initial", "Required population failure",
                                                  Core::RuntimeResultSeverity::Recoverable)
                   : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnWorldReady(World::World&) override {
        ++probe.ready;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext&) override {
        ++probe.ticks;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult
    OnWorldClosing(World::World&, ObjectRuntime::ObjectCloseAccess,
                          EngineRuntime::WorldCloseReason) override {
        ++probe.closed;
        return {};
    }
    StartupProbe& probe;

public:
    EngineRuntime::ILevelPreparationHost* QueryLevelPreparationHost() noexcept override { return this; }
    EngineRuntime::IAdditiveLevelHost* QueryAdditiveLevelHost() noexcept override { return this; }
};
class DeferredSource final : public EngineRuntime::IGameInstanceSource {
public:
    explicit DeferredSource(StartupProbe& p) : probe(p) {
    }
    Core::RuntimeResult Create(EngineRuntime::GameInstancePtr& out) override {
        out = std::make_unique<DeferredProbe>(probe);
        return Core::RuntimeResult::Success();
    }
    StartupProbe& probe;
};
}
JET_TEST(
    "Direct Level startup publishes empty main without fabricating a camera and atomically rejects a required population fault") {
    for (unsigned mode = 0; mode < 2; ++mode) {
        StartupProbe p;
        p.levelRoot = true;
        p.populations = mode ? 4 : 1;
        if (mode)
            p.failSlot = 2;
        DeferredSource source(p);
        Tests::NullRenderBackend graphics;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 23400 + mode));
        JET_CHECK(runtime.Initialize({}));
        JET_CHECK(!runtime.CurrentWorld());
        for (unsigned i = 0; i < 8; ++i)
            JET_CHECK(runtime.Tick(0, {}));
        auto status = runtime.GetStartupStatus();
        JET_CHECK(status.level.bytes[0] == 1 && !status.world.IsValid());
        if (!mode) {
            JET_CHECK(status.state == EngineRuntime::StartupState::Ready &&
                      runtime.CurrentWorld() && p.ready == 1);
            JET_CHECK(runtime.CurrentWorld()->AliveEntityCount() == 0);
        } else {
            JET_CHECK(status.state == EngineRuntime::StartupState::Failed &&
                      !runtime.CurrentWorld() && p.ready == 0);
            JET_CHECK(runtime.Objects().AliveCount() == 0);
        }
        JET_CHECK(runtime.FinalizeShutdown());
    }
}
JET_TEST(
    "Deferred Initialize publishes no World and zero-time transitions advance required preparation") {
    StartupProbe p;
    DeferredSource source(p);
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 1240));
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(!runtime.CurrentWorld() && p.opened == 0 && p.ready == 0);
    for (int i = 0; i < 4; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld() && p.opened == 1 && p.ready == 1 && p.ticks == 4);
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(p.closed == 1);
}
JET_TEST(
    "Deferred invalid required content remains worldless with ordinary session frames and no fallback") {
    StartupProbe p;
    p.fail = true;
    DeferredSource source(p);
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 1241));
    JET_CHECK(runtime.Initialize({}));
    for (int i = 0; i < 4; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(!runtime.CurrentWorld() && p.opened == 0 && p.ready == 0 && p.prepared == 1 &&
              p.ticks == 4);
    JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST(
    "Deferred failed or throwing initialization can finalize after rollback without calling a released preparation owner") {
    for (int mode = 1; mode <= 2; ++mode) {
        StartupProbe p;
        p.failInit = mode;
        p.levelRoot = true;
        DeferredSource source(p);
        Tests::NullRenderBackend graphics;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 23950 + mode));
        JET_CHECK(!runtime.Initialize({}));
        JET_CHECK(!runtime.CurrentWorld() && runtime.Objects().AliveCount() == 0 &&
                  p.prepared == 0 && p.opened == 0);
        JET_CHECK(runtime.FinalizeShutdown());
        JET_CHECK(runtime.FinalizeShutdown());
    }
}
