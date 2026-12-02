#include "Host/PlayApplication.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "TestFramework.h"
#include <algorithm>
#include <cstring>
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
using namespace JetEngine;
using namespace GameFramework;
namespace {
struct FaultProbe {
    int stage = 0, position = 0, slot = 2;
    bool throwing = false, load = false, buffer = false, failStartup = false, recover = false;
    int constructors = 0, ready = 0, worldless = 0;
    PlayContentRequestId token{}, buffered{}, travel{};
    std::vector<int> events;
    std::array<PlayEndReason, 9> reasons{};
};
FaultProbe* fault = nullptr;
Core::RuntimeResult Inject(int stage, int index) {
    if (fault->stage == stage && index == fault->slot * 3 + fault->position) {
        if (fault->throwing)
            throw 1;
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Test.Primary",
                                            "Injected failure.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    return Core::RuntimeResult::Success();
}
class FaultActor final : public PlayObject {
    JET_OBJECT_BODY(FaultActor, PlayObject)
public:
    explicit FaultActor(int index) : index_(index) {
        ++fault->constructors;
        if (!Inject(1, index))
            throw 1;
    }

private:
    Core::RuntimeResult OnPrepare() override {
        fault->events.push_back(100 + index_);
        return Inject(3, index_);
    }
    Core::RuntimeResult OnStart() override {
        fault->events.push_back(200 + index_);
        return Inject(4, index_);
    }
    Core::RuntimeResult OnStop(PlayEndReason reason) override {
        fault->reasons[index_] = reason;
        fault->events.push_back(300 + index_);
        return Inject(6, index_);
    }
    Core::RuntimeResult OnRelease() override {
        fault->reasons[index_] = EndingReason();
        fault->events.push_back(400 + index_);
        return Inject(7, index_);
    }
    int index_;
};
JET_OBJECT_IMPL_NO_FACTORY(FaultActor, PlayObject)
class FaultProvider final : public IPlayLevelContentSession {
    Core::RuntimeResult Configure(PlayTypeRegistry& t) override {
        return t.Register<FaultActor>();
    }
    Core::RuntimeResult PrepareStartup(Asset::AssetId, Asset::AssetAccess,
                                       EngineRuntime::LevelOperationStatus& s) override {
        if (fault->failStartup)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "Test.World",
                                                "Bad World.",
                                                Core::RuntimeResultSeverity::Recoverable);
        s.actual = EngineRuntime::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    std::string_view WorldName() const noexcept override {
        return "Faults";
    }
    EngineRuntime::InitialLevelSet InitialLevels() const noexcept override {
        EngineRuntime::InitialLevelSet s;
        s.count = 3;
        for (int i = 0; i < 3; ++i) {
            std::strcpy(s.levels[i].key.data(), i == 0 ? "persistent" : i == 1 ? "a" : "b");
            s.levels[i].required = i < 2;
            s.levels[i].asset.bytes[0] = std::uint8_t(i + 1);
        }
        return s;
    }
    Core::RuntimeResult PrepareLevel(const PlayContentAttempt&, Asset::AssetAccess,
                                     EngineRuntime::LevelOperationStatus& s) override {
        s.actual = EngineRuntime::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Populate(std::uint32_t slot, PlayLevel level, PlayViewpoint&) override {
        for (int i = 0; i < 3; ++i) {
            auto made = level.Create<FaultActor>({}, int(slot) * 3 + i);
            if (!made)
                return made.result;
        }
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult ReleaseLevel(EngineRuntime::ContentOperationId) override {
        return {};
    }
    EngineRuntime::GameCleanupResult CloseChecked() override {
        return {};
    }
};
class FaultFactory final : public IPlayLevelContentFactory {
    Core::RuntimeResult CreateSession(PlayPlanStorage,
                                      Core::Owned<IPlayLevelContentSession>& out) override {
        out = std::make_unique<FaultProvider>();
        return Core::RuntimeResult::Success();
    }
};
class FaultGame final : public PlayGame {
    Core::RuntimeResult OnLevelInstanceSetup(PlayLevel,
                                             const PlayLevelInstanceInfo& info) override {
        return Inject(2, (info.levelAsset.bytes[0] - 1) * 3 + fault->position);
    }
    Core::RuntimeResult OnLevelInstanceReady(PlayLevel,
                                             const PlayLevelInstanceInfo& info) override {
        ++fault->ready;
        if (fault->buffer && info.levelAsset.bytes[0] == 3) {
            auto r = GetWorld().UnloadLevel("a");
            JET_CHECK(r);
            fault->buffered = r.operation;
        }
        return Inject(5, (info.levelAsset.bytes[0] - 1) * 3 + fault->position);
    }
    Core::RuntimeResult OnFrame(float) override {
        PlayStartupStatus status;
        JET_CHECK(StartupStatus(status));
        if (!GetWorld().IsOpen()) {
            ++fault->worldless;
            JET_CHECK(!GetWorld().LoadLevel("a"));
            if (fault->recover) {
                fault->recover = false;
                Asset::AssetId id;
                id.bytes[0] = 2;
                auto r = OpenWorld(id);
                JET_CHECK(r && r.operation.IsValid());
                fault->travel = r.operation;
            }
        }
        if (fault->travel.IsValid()) {
            PlayLevelStatus s;
            JET_CHECK(RequestStatus(fault->travel, s));
        }
        if (fault->load) {
            fault->load = false;
            auto r = GetWorld().LoadLevel("b");
            JET_CHECK(r);
            fault->token = r.operation;
        }
        return Core::RuntimeResult::Success();
    }
};
Core::Owned<PlayGame> MakeFaultGame() {
    return std::make_unique<FaultGame>();
}
void RunFault(int stage, int position, bool throwing, bool initial, int initialSlot = 1) {
    FaultProbe p;
    p.stage = stage;
    p.position = position;
    p.throwing = throwing;
    p.slot = initial ? initialSlot : 2;
    fault = &p;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    EngineRuntime::SourceBootOptions boot;
    boot.world.bytes[0] = 1;
    JET_CHECK(
        CreatePlayApplication(MakeFaultGame, {}, std::make_unique<FaultFactory>(), boot, source));
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 19500));
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(runtime.Tick(0, {}));
    const bool rollback = stage <= 5;
    if (initial && rollback) {
        JET_CHECK(!runtime.CurrentWorld());
        JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Failed);
        JET_CHECK(runtime.Objects().AliveCount() == 0);
    } else {
        JET_CHECK(runtime.CurrentWorld());
        auto id = runtime.CurrentWorld()->Id();
        p.load = true;
        JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(runtime.Tick(0, {}));
        if (!rollback) {
            EngineRuntime::LevelRequestReceipt r;
            JET_CHECK(runtime.RequestLevel(2, EngineRuntime::LevelTarget::Unloaded, r));
            p.token = {r.operation.domain, r.operation.world, r.operation.attempt, r.operation.slot,
                       r.operation.generation};
            JET_CHECK(runtime.Tick(0, {}));
        }
        EngineRuntime::LevelOperationStatus s;
        JET_CHECK(runtime.LevelStatus(
            {p.token.domain, p.token.world, p.token.attempt, p.token.slot, p.token.generation}, s));
        JET_CHECK(s.state == EngineRuntime::ContentOperationState::Failed &&
                  s.code == Core::RuntimeResultCode::GameFailure);
        JET_CHECK(runtime.CurrentWorld()->Id() == id && runtime.Objects().AliveCount() == 12);
    }
    auto constructors = p.constructors;
    auto events = p.events.size();
    for (int i = 0; i < 4; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.constructors == constructors && p.events.size() == events);
    bool release = false;
    for (int event : p.events) {
        if (event >= 400)
            release = true;
        if (event >= 300 && event < 400)
            JET_CHECK(!release);
    }
    for (int i = initial ? 0 : 6; i < 9; ++i) {
        auto count = [&](int base) {
            return std::count(p.events.begin(), p.events.end(), base + i);
        };
        JET_CHECK(count(100) <= 1 && count(200) <= 1 && count(300) <= 1 &&
                  count(400) == count(100));
        bool started = count(200) && !(stage == 4 && i == p.slot * 3 + position);
        JET_CHECK(count(300) == (count(400) && started ? 1 : 0));
    }
    if (rollback && stage >= 3) {
        for (int i = p.slot * 3; i < p.slot * 3 + 3; ++i)
            if (p.reasons[i] != PlayEndReason::None) {
                auto expected =
                    initial ? PlayEndReason::StartupFailed : PlayEndReason::LevelActivationFailed;
                if (i == p.slot * 3 + position && stage == 3)
                    expected = PlayEndReason::PrepareFailed;
                if (i == p.slot * 3 + position && stage == 4)
                    expected = PlayEndReason::StartFailed;
                JET_CHECK(p.reasons[i] == expected);
            }
    }
    JET_CHECK(runtime.FinalizeShutdown());
}
}
JET_TEST(
    "Level faults at every cohort position preserve survivors reasons pairing and latch failed revisions") {
    for (int stage = 1; stage <= 7; ++stage)
        for (int position = 0; position < 3; ++position)
            for (bool throwing : {false, true})
                RunFault(stage, position, throwing, false);
}
JET_TEST("Required initial faults rollback every population with all Stop before any Release") {
    for (int slot = 0; slot < 2; ++slot)
        for (int stage = 1; stage <= 5; ++stage)
            for (int position = 0; position < 3; ++position)
                for (bool throwing : {false, true})
                    RunFault(stage, position, throwing, true, slot);
}
JET_TEST(
    "Candidate commands wait until a later committed transition and rollback discards their tokens") {
    for (bool fail : {false, true}) {
        FaultProbe p;
        p.buffer = true;
        p.stage = fail ? 5 : 0;
        fault = &p;
        Core::Owned<EngineRuntime::IGameInstanceSource> source;
        EngineRuntime::SourceBootOptions boot;
        boot.world.bytes[0] = 1;
        JET_CHECK(CreatePlayApplication(MakeFaultGame, {}, std::make_unique<FaultFactory>(), boot,
                                        source));
        Tests::NullRenderBackend graphics;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 19501));
        JET_CHECK(runtime.Initialize({}));
        JET_CHECK(runtime.Tick(0, {}));
        p.load = true;
        JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(runtime.Tick(0, {}));
        EngineRuntime::LevelOperationStatus a, op;
        JET_CHECK(runtime.LevelStatus(1, a));
        JET_CHECK(a.actual == EngineRuntime::LevelActualState::Active);
        JET_CHECK(runtime.LevelStatus({p.buffered.domain, p.buffered.world, p.buffered.attempt,
                                       p.buffered.slot, p.buffered.generation},
                                      op));
        JET_CHECK(op.state == (fail ? EngineRuntime::ContentOperationState::Cancelled
                                    : EngineRuntime::ContentOperationState::Queued));
        JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(runtime.LevelStatus(1, a));
        JET_CHECK(a.actual == (fail ? EngineRuntime::LevelActualState::Active
                                    : EngineRuntime::LevelActualState::Unloaded));
        JET_CHECK(runtime.FinalizeShutdown());
    }
}
JET_TEST("PlayGame worldless frames expose copied status and explicit AssetId recovery") {
    FaultProbe p;
    p.failStartup = true;
    fault = &p;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    EngineRuntime::SourceBootOptions boot;
    boot.world.bytes[0] = 1;
    JET_CHECK(
        CreatePlayApplication(MakeFaultGame, {}, std::make_unique<FaultFactory>(), boot, source));
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 19502));
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.worldless == 1 && p.constructors == 0);
    p.failStartup = false;
    p.recover = true;
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(!runtime.CurrentWorld() && p.travel.IsValid());
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld() && runtime.GetStartupStatus().world.bytes[0] == 2 &&
              p.constructors == 6);
    JET_CHECK(runtime.FinalizeShutdown());
}
