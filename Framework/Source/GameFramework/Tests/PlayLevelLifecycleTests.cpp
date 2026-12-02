#include "SceneComponent.h"
#include "Host/PlayApplication.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "TestFramework.h"
#include <vector>
#include <string>
#include <cstring>
#include <algorithm>
#include "LevelManagerTestFixture.h"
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
struct LifecycleProbe {
    int action = 0, prepared = 0, ready = 0;
    bool failReady = false;
    EngineRuntime::EngineRuntime* runtime = nullptr;
    std::array<PlayLevel, 3> levels{};
    std::array<PlayObjectRef, 3> refs{};
    PlayWorld world{};
    PlayObjectRef dynamic{}, pending{};
    PlayContentRequestId load{}, unload{};
    std::vector<std::string> events;
    std::array<int, 3> updates{};
};
LifecycleProbe* lifecycle = nullptr;
class LevelActor final : public PlayObject {
    JET_OBJECT_BODY(LevelActor, PlayObject)
public:
    explicit LevelActor(int n) : n_(n) {
    }

private:
    Core::RuntimeResult OnPrepare() override {
        lifecycle->events.push_back("P" + std::to_string(n_));
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStart() override {
        lifecycle->events.push_back("S" + std::to_string(n_));
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnUpdate(float) override {
        if (n_ < 3)
            ++lifecycle->updates[n_];
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStop(PlayEndReason reason) override {
        lifecycle->events.push_back("T" + std::to_string(n_) + ":" +
                                    std::to_string(unsigned(reason)));
        if (reason == PlayEndReason::LevelUnloaded ||
            reason == PlayEndReason::LevelActivationFailed) {
            JET_CHECK(GetTransform(final_));
            if (n_ < 3)
                JET_CHECK(GetLevel().Inspect(lifecycle->refs[n_]).result);
            JET_CHECK(!GetLevel().Create<LevelActor>({}, 9));
            JET_CHECK(!GetWorld().RequestDestroy(lifecycle->refs[0]));
        }
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnRelease() override {
        lifecycle->events.push_back("E" + std::to_string(n_));
        return Core::RuntimeResult::Success();
    }
    int n_;
    Math::Transform final_ = Math::Transform::Identity();
};
JET_OBJECT_IMPL_NO_FACTORY(LevelActor, PlayObject)
class LifecycleProvider final : public IPlayLevelContentSession {
    Core::RuntimeResult Configure(PlayTypeRegistry& t) override {
        return t.Register<LevelActor>();
    }
    Core::RuntimeResult PrepareStartup(Asset::AssetId, Asset::AssetAccess,
                                       EngineRuntime::LevelOperationStatus& s) override {
        s.actual = EngineRuntime::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    std::string_view WorldName() const noexcept override {
        return "Lifecycle";
    }
    EngineRuntime::InitialLevelSet InitialLevels() const noexcept override {
        EngineRuntime::InitialLevelSet s;
        s.count = 3;
        const char* keys[] = {"persistent", "room_a", "room_b"};
        for (unsigned i = 0; i < 3; ++i) {
            std::strcpy(s.levels[i].key.data(), keys[i]);
            s.levels[i].asset.bytes[0] = std::uint8_t(i + 1);
            s.levels[i].required = i < 2;
        }
        return s;
    }
    Core::RuntimeResult PrepareLevel(const PlayContentAttempt&, Asset::AssetAccess,
                                     EngineRuntime::LevelOperationStatus& s) override {
        s.actual = ++lifecycle->prepared % 2 ? EngineRuntime::LevelActualState::Loading
                                             : EngineRuntime::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Populate(std::uint32_t slot, PlayLevel level, PlayViewpoint&) override {
        PlaySpawnDesc spawn;
        spawn.updateEnabled = true;
        auto made = level.Create<LevelActor>(spawn, int(slot));
        if (made) {
            lifecycle->levels[slot] = level;
            lifecycle->refs[slot] = made.object;
        }
        return made.result;
    }
    EngineRuntime::GameCleanupResult ReleaseLevel(EngineRuntime::ContentOperationId) override {
        return {};
    }
    EngineRuntime::GameCleanupResult CloseChecked() override {
        return {};
    }
};
class LifecycleFactory final : public IPlayLevelContentFactory {
    Core::RuntimeResult CreateSession(PlayPlanStorage,
                                      Core::Owned<IPlayLevelContentSession>& out) override {
        out = std::make_unique<LifecycleProvider>();
        return Core::RuntimeResult::Success();
    }
};
class LifecycleGame final : public PlayGame {
    Core::RuntimeResult OnLevelInstanceReady(PlayLevel level,
                                             const PlayLevelInstanceInfo& info) override {
        ++lifecycle->ready;
        auto found = level.Find<LevelActor>(lifecycle->refs[info.levelAsset.bytes[0] - 1]);
        JET_CHECK(found && found.state == PlayReferenceState::Pending && !found.borrow);
        if (info.levelAsset.bytes[0] == 3) {
            JET_CHECK(!GetWorld().SetViewpoint({lifecycle->refs[0]}));
            auto made = level.Create<LevelActor>({}, 8);
            JET_CHECK(made);
            lifecycle->pending = made.object;
            if (lifecycle->failReady)
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                    "Test.Ready", "Injected additive failure.",
                                                    Core::RuntimeResultSeverity::Recoverable);
        }
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnFrame(float) override {
        auto world = GetWorld();
        if (!world.IsOpen())
            return Core::RuntimeResult::Success();
        lifecycle->world = world;
        if (lifecycle->action == 1) {
            auto result = world.LoadLevel("room_b");
            JET_CHECK(result);
            lifecycle->load = result.operation;
            auto again = world.LoadLevel("room_b");
            JET_CHECK(again && again.disposition == PlayContentDisposition::Coalesced);
            JET_CHECK(!world.UnloadLevel("persistent"));
        }
        if (lifecycle->action == 2) {
            auto made = lifecycle->levels[1].Create<LevelActor>({}, 4);
            JET_CHECK(made);
            lifecycle->dynamic = made.object;
            auto unload = world.UnloadLevel("room_a");
            JET_CHECK(unload);
            lifecycle->unload = unload.operation;
            JET_CHECK(lifecycle->levels[1].IsOpen());
        }
        if (lifecycle->action == 3) {
            PlayLevelStatus status;
            JET_CHECK(world.RequestStatus(lifecycle->unload, status));
            JET_CHECK(status.state == PlayContentState::Succeeded &&
                      status.code == Core::RuntimeResultCode::Success);
            JET_CHECK(world.Inspect(lifecycle->refs[1]).state == PlayReferenceState::Expired);
            JET_CHECK(lifecycle->levels[1].Inspect(lifecycle->refs[1]).result.Code() ==
                      Core::RuntimeResultCode::Cancelled);
            JET_CHECK(world.Find<LevelActor>(lifecycle->refs[0]).borrow);
            JET_CHECK(world.Find<LevelActor>(lifecycle->refs[2]).borrow);
        }
        if (lifecycle->action == 4) {
            JET_CHECK(world.LoadLevel("room_a"));
        }
        if (lifecycle->action == 5) {
            PlayLevelStatus status;
            JET_CHECK(world.RequestStatus(lifecycle->load, status));
            JET_CHECK(status.state == PlayContentState::Failed &&
                      status.code == Core::RuntimeResultCode::GameFailure);
            JET_CHECK(world.Find<LevelActor>(lifecycle->refs[0]).borrow);
            JET_CHECK(world.Find<LevelActor>(lifecycle->refs[1]).borrow);
        }
        lifecycle->action = 0;
        return Core::RuntimeResult::Success();
    }
};
Core::Owned<PlayGame> LifecycleGameFactory() {
    return std::make_unique<LifecycleGame>();
}
}
JET_TEST(
    "Selective Level unload ends authored and pending dynamic members and preserves World Common and other Level views") {
    LifecycleProbe p;
    lifecycle = &p;
    EngineRuntime::SourceBootOptions boot;
    boot.world.bytes[0] = 1;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(CreatePlayApplication(LifecycleGameFactory, {}, std::make_unique<LifecycleFactory>(),
                                    boot, source));
    JetEngine::Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 19100));
    p.runtime = &runtime;
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(runtime.Tick(.01, {}));
    auto* world = runtime.CurrentWorld();
    JET_CHECK(world);
    auto common = p.refs[0];
    p.action = 1;
    JET_CHECK(runtime.Tick(.01, {}));
    for (int i = 0; i < 4; ++i)
        JET_CHECK(runtime.Tick(.01, {}));
    JET_CHECK(p.ready == 3 && runtime.CurrentWorld() == world && p.refs[0] == common);
    auto old = p.levels[1].Reference();
    p.action = 2;
    JET_CHECK(runtime.Tick(.01, {}));
    JET_CHECK(runtime.Tick(.01, {}));
    p.action = 3;
    JET_CHECK(runtime.Tick(.01, {}));
    JET_CHECK(p.updates[0] > 5 && p.updates[2] > 0);
    bool release = false;
    int stopped = 0;
    for (auto& event : p.events) {
        if (event == "E1")
            release = true;
        if (event == "T1:8") {
            JET_CHECK(!release);
            ++stopped;
        }
        JET_CHECK(event != "P4" && event != "S4" && event != "E4");
    }
    JET_CHECK(stopped == 1);
    p.action = 4;
    JET_CHECK(runtime.Tick(0, {}));
    for (int i = 0; i < 4; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.levels[1].Reference().generation != old.generation);
    JET_CHECK(p.refs[0] == common);
    auto begin = p.events.size();
    JET_CHECK(runtime.FinalizeShutdown());
    auto first = p.events.begin() + begin;
    JET_CHECK(std::find(first, p.events.end(), "T2:3") < std::find(first, p.events.end(), "T1:3"));
    JET_CHECK(std::find(first, p.events.end(), "T1:3") < std::find(first, p.events.end(), "T0:3"));
    release = false;
    for (auto i = first; i != p.events.end(); ++i) {
        if ((*i)[0] == 'E')
            release = true;
        if (release)
            JET_CHECK((*i)[0] != 'T');
    }
}
JET_TEST(
    "Additive Ready failure rolls back only candidate and does not retry constructors each frame") {
    LifecycleProbe p;
    p.failReady = true;
    lifecycle = &p;
    EngineRuntime::SourceBootOptions boot;
    boot.world.bytes[0] = 1;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(CreatePlayApplication(LifecycleGameFactory, {}, std::make_unique<LifecycleFactory>(),
                                    boot, source));
    JetEngine::Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 19101));
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(runtime.Tick(0, {}));
    auto* world = runtime.CurrentWorld();
    p.action = 1;
    JET_CHECK(runtime.Tick(0, {}));
    for (int i = 0; i < 8; ++i)
        JET_CHECK(runtime.Tick(.01, {}));
    JET_CHECK(runtime.CurrentWorld() == world && p.ready == 3 && p.prepared == 2 &&
              runtime.Objects().AliveCount() == 4);
    p.action = 5;
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(std::count(p.events.begin(), p.events.end(), "T2:9") == 1 &&
              std::count(p.events.begin(), p.events.end(), "E2") == 1);
    JET_CHECK(std::count(p.events.begin(), p.events.end(), "P8") == 0);
    JET_CHECK(runtime.FinalizeShutdown());
}
namespace {
struct DynamicLifecycleWitness {
    PlayLevel old{}, persistent{}, peer{};
    PlayObjectRef pending{};
};
DynamicLifecycleWitness* dynamicLifecycle = nullptr;
}
JET_TEST(
    "AssetId selective unload expires only the target including a pending child and preserves peer views and World time") {
    using namespace GameFramework::Tests;
    ManagerProbe p;
    p.initialRequired = 3;
    DynamicLifecycleWitness witness;
    dynamicLifecycle = &witness;
    p.action = +[](PlayLevelManager levels, ManagerProbe& p, ManagerPhase stage, Asset::AssetId) {
        if (stage != ManagerPhase::Frame || p.finished)
            return Core::RuntimeResult::Success();
        auto& w = *dynamicLifecycle;
        PlayLevelStatus status;
        if (!p.phase) {
            JET_CHECK(levels.GetPersistentLevel(w.persistent) &&
                      levels.GetLevel(ManagerAsset(2), w.peer));
            auto r = levels.LoadStreamLevel(ManagerAsset(5));
            JET_CHECK(r);
            p.load = r.operation;
            ++p.phase;
        } else if (p.phase == 1) {
            JET_CHECK(levels.RequestStatus(p.load, status));
            if (status.state != PlayContentState::Succeeded)
                return Core::RuntimeResult::Success();
            JET_CHECK(levels.GetLevel(ManagerAsset(5), w.old));
            auto child = w.old.Create<ManagerActor>({}, ManagerAsset(5));
            JET_CHECK(child);
            w.pending = child.object;
            auto r = levels.UnloadStreamLevel(ManagerAsset(5));
            JET_CHECK(r);
            p.unload = r.operation;
            JET_CHECK(w.old.IsOpen());
            ++p.phase;
        } else {
            JET_CHECK(levels.RequestStatus(p.unload, status));
            if (status.state != PlayContentState::Succeeded)
                return Core::RuntimeResult::Success();
            JET_CHECK(w.old.Inspect(w.pending).result.Code() == Core::RuntimeResultCode::Cancelled);
            JET_CHECK(w.persistent.IsOpen() && w.peer.IsOpen());
            PlayLevel peer;
            JET_CHECK(levels.GetLevel(ManagerAsset(2), peer) &&
                      peer.Reference().generation == w.peer.Reference().generation);
            JET_CHECK(p.stops[5] == 1 && p.releases[5] == 1);
            JET_CHECK(levels.LevelStatus(ManagerAsset(5), status) &&
                      status.actual == PlayLevelState::Unloaded);
            p.finished = true;
        }
        return Core::RuntimeResult::Success();
    };
    ManagerFixture fixture;
    JET_CHECK(fixture.Open(p));
    fixture.Ready();
    const auto world = fixture.runtime->CurrentWorld()->Id();
    for (unsigned i = 0; i < 12 && !p.finished; ++i)
        JET_CHECK(fixture.Tick());
    JET_CHECK(p.finished && fixture.runtime->CurrentWorld()->Id() == world &&
              fixture.runtime->CurrentWorld()->TimeSeconds() > .02);
}
namespace {
struct AdmissionEndingWitness {
    unsigned cycles = 0;
    std::vector<unsigned> stops, releases;
    bool releaseStarted = false;
};
AdmissionEndingWitness* admissionEnding = nullptr;
}
JET_TEST(
    "Reused dynamic native indices close by admission order beyond sixteen ranks with persistent last and Stop before Release") {
    using namespace GameFramework::Tests;
    ManagerProbe p;
    p.initialRequired = 3;
    AdmissionEndingWitness witness;
    admissionEnding = &witness;
    p.action =
        +[](PlayLevelManager levels, ManagerProbe& p, ManagerPhase stage, Asset::AssetId asset) {
            auto& w = *admissionEnding;
            if (stage == ManagerPhase::Stop) {
                JET_CHECK(!w.releaseStarted);
                w.stops.push_back(asset.bytes[0]);
            }
            if (stage == ManagerPhase::Release) {
                w.releaseStarted = true;
                w.releases.push_back(asset.bytes[0]);
            }
            if (stage != ManagerPhase::Frame || p.finished)
                return Core::RuntimeResult::Success();
            PlayLevelStatus status;
            if (!p.phase) {
                auto r = levels.LoadStreamLevel(ManagerAsset(5));
                JET_CHECK(r);
                p.load = r.operation;
                p.phase = 1;
            } else if (p.phase == 1) {
                JET_CHECK(levels.RequestStatus(p.load, status));
                if (status.state != PlayContentState::Succeeded)
                    return Core::RuntimeResult::Success();
                w.releaseStarted = false;
                auto r = levels.UnloadStreamLevel(ManagerAsset(2));
                JET_CHECK(r);
                p.unload = r.operation;
                p.phase = 2;
            } else if (p.phase == 2) {
                JET_CHECK(levels.RequestStatus(p.unload, status));
                if (status.state != PlayContentState::Succeeded)
                    return Core::RuntimeResult::Success();
                auto r = levels.LoadStreamLevel(ManagerAsset(2));
                JET_CHECK(r);
                p.load = r.operation;
                p.phase = 3;
            } else {
                JET_CHECK(levels.RequestStatus(p.load, status));
                if (status.state != PlayContentState::Succeeded)
                    return Core::RuntimeResult::Success();
                if (++w.cycles == 20)
                    p.finished = true;
                else
                    p.phase = 1;
            }
            return Core::RuntimeResult::Success();
        };
    ManagerFixture fixture;
    JET_CHECK(fixture.Open(p));
    fixture.Ready();
    for (unsigned i = 0; i < 100 && !p.finished; ++i)
        JET_CHECK(fixture.Tick());
    JET_CHECK(p.finished);
    witness.stops.clear();
    witness.releases.clear();
    witness.releaseStarted = false;
    JET_CHECK(fixture.runtime->FinalizeShutdown());
    JET_CHECK((witness.stops == std::vector<unsigned>{2, 5, 3, 1}));
    JET_CHECK(witness.releases == witness.stops);
}
