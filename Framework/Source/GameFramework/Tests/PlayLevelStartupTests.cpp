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
using namespace GameFramework;
struct InitialProbe {
    int fail = 0, frames = 0, ready = 0, constructed = 0;
    bool removeInStart = false;
    std::array<PlayEndReason, 2> reasons{};
    EngineRuntime::EngineRuntime* runtime = nullptr;
    std::vector<std::string> events;
    std::array<PlayObjectRef, 2> refs{};
};
InitialProbe* initialProbe = nullptr;
Core::RuntimeResult InitialFailure() {
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Initial.Injected",
                                        "Required cohort failed.",
                                        Core::RuntimeResultSeverity::Recoverable);
}
class InitialActor final : public PlayObject {
    JET_OBJECT_BODY(InitialActor, PlayObject)
public:
    InitialActor(int value, bool child = false) : value_(value), child_(child) {
        ++initialProbe->constructed;
    }

private:
    Core::RuntimeResult OnPrepare() override {
        initialProbe->events.push_back("P" + std::to_string(value_));
        Math::Transform t = Math::Transform::Identity();
        auto r = GetTransform(t);
        if (!r)
            return r;
        if (!child_) {
            auto made = GetLevel().Create<InitialActor>({}, value_ + 100, true);
            if (!made)
                return made.result;
        }
        return initialProbe->fail == 1 && value_ == 1 ? InitialFailure()
                                                      : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStart() override {
        initialProbe->events.push_back("S" + std::to_string(value_));
        if (initialProbe->removeInStart && value_ == 0)
            return RequestDestroy().result;
        return initialProbe->fail == 2 && value_ == 1 ? InitialFailure()
                                                      : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStop(PlayEndReason reason) override {
        if (value_ < 2)
            initialProbe->reasons[value_] = reason;
        initialProbe->events.push_back("T" + std::to_string(value_));
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnRelease() override {
        initialProbe->events.push_back("E" + std::to_string(value_));
        return Core::RuntimeResult::Success();
    }
    int value_ = 0;
    bool child_ = false;
};
JET_OBJECT_IMPL_NO_FACTORY(InitialActor, PlayObject)
class InitialProvider final : public IPlayLevelContentSession {
public:
    Core::RuntimeResult Configure(PlayTypeRegistry& types) override {
        return types.Register<InitialActor>();
    }
    Core::RuntimeResult PrepareStartup(Asset::AssetId, Asset::AssetAccess,
                                       EngineRuntime::LevelOperationStatus& status) override {
        status.actual = EngineRuntime::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    std::string_view WorldName() const noexcept override {
        return "InitialCohorts";
    }
    EngineRuntime::InitialLevelSet InitialLevels() const noexcept override {
        EngineRuntime::InitialLevelSet set;
        set.count = 2;
        std::strcpy(set.levels[0].key.data(), "persistent");
        std::strcpy(set.levels[1].key.data(), "room_a");
        for (unsigned i = 0; i < 2; ++i) {
            set.levels[i].asset.bytes[0] = std::uint8_t(i + 1);
            set.levels[i].required = true;
        }
        return set;
    }
    Core::RuntimeResult Populate(std::uint32_t slot, PlayLevel level, PlayViewpoint&) override {
        auto made = level.Create<InitialActor>({}, int(slot));
        if (made)
            initialProbe->refs[slot] = made.object;
        return made.result;
    }
    EngineRuntime::GameCleanupResult CloseChecked() override {
        return {};
    }
};
class InitialFactory final : public IPlayLevelContentFactory {
    Core::RuntimeResult CreateSession(PlayPlanStorage,
                                      Core::Owned<IPlayLevelContentSession>& out) override {
        out = std::make_unique<InitialProvider>();
        return Core::RuntimeResult::Success();
    }
};
class InitialGame final : public PlayGame {
    Core::RuntimeResult OnLevelInstanceReady(PlayLevel level,
                                             const PlayLevelInstanceInfo& info) override {
        ++initialProbe->ready;
        initialProbe->events.push_back("R" + std::to_string(info.instance.index));
        if (initialProbe->runtime->CurrentWorld())
            return InitialFailure();
        auto found = level.Find<InitialActor>(initialProbe->refs[info.instance.index]);
        if (!found ||
            found.state != (initialProbe->removeInStart && info.instance.index == 0
                                ? PlayReferenceState::Ending
                                : PlayReferenceState::Pending) ||
            found.borrow)
            return InitialFailure();
        return initialProbe->fail == 3 && info.instance.index == 1 ? InitialFailure()
                                                                   : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnFrame(float) override {
        ++initialProbe->frames;
        return Core::RuntimeResult::Success();
    }
};
Core::Owned<PlayGame> InitialGameFactory() {
    return std::make_unique<InitialGame>();
}
}
JET_TEST(
    "Initial publication waits for every required Ready and hook-created children keep their next boundary") {
    InitialProbe p;
    initialProbe = &p;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    EngineRuntime::SourceBootOptions boot;
    boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
    boot.world.bytes[0] = 1;
    JET_CHECK(CreatePlayApplication(InitialGameFactory, {}, std::make_unique<InitialFactory>(),
                                    boot, source));
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 18000));
    p.runtime = &runtime;
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(!runtime.CurrentWorld());
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld());
    JET_CHECK(p.events.size() >= 8);
    JET_CHECK(std::vector<std::string>(p.events.begin(), p.events.begin() + 6) ==
              std::vector<std::string>({"P0", "P1", "S0", "S1", "R0", "R1"}));
    JET_CHECK(runtime.CurrentWorld()->AliveEntityCount() == 4 && p.ready == 2);
    JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST(
    "Required Prepare Start or Ready failure rolls back all startup populations Stop before Release with no publication") {
    for (int fail : {1, 2, 3}) {
        InitialProbe p;
        p.fail = fail;
        initialProbe = &p;
        Core::Owned<EngineRuntime::IGameInstanceSource> source;
        EngineRuntime::SourceBootOptions boot;
        boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
        boot.world.bytes[0] = 1;
        JET_CHECK(CreatePlayApplication(InitialGameFactory, {}, std::make_unique<InitialFactory>(),
                                        boot, source));
        Tests::NullRenderBackend graphics;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 18001));
        p.runtime = &runtime;
        JET_CHECK(runtime.Initialize({}));
        JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(!runtime.CurrentWorld());
        JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Failed);
        JET_CHECK(runtime.Objects().AliveCount() == 0);
        bool release = false;
        for (const auto& event : p.events) {
            if (event[0] == 'E')
                release = true;
            if (release)
                JET_CHECK(event[0] != 'T');
            JET_CHECK(event != "P100" && event != "P101");
        }
        auto count = p.events.size();
        for (int i = 0; i < 3; ++i)
            JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(p.events.size() == count && p.frames == 4);
        JET_CHECK(runtime.FinalizeShutdown());
    }
}

JET_TEST("Initial scope capacity reserves every required Level before the first constructor") {
    InitialProbe p;
    initialProbe = &p;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    EngineRuntime::SourceBootOptions boot;
    boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
    boot.world.bytes[0] = 1;
    PlayLimits limits;
    limits.maxScopeSlots = 3;
    JET_CHECK(CreatePlayApplication(InitialGameFactory, limits, std::make_unique<InitialFactory>(),
                                    boot, source));
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 18002));
    p.runtime = &runtime;
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(!runtime.CurrentWorld());
    JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Failed);
    JET_CHECK(runtime.GetStartupStatus().code == Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(p.constructed == 0 && p.events.empty());
    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Initial self removal cannot Release ahead of a later required Ready failure rollback") {
    InitialProbe p;
    p.fail = 3;
    p.removeInStart = true;
    initialProbe = &p;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    EngineRuntime::SourceBootOptions boot;
    boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
    boot.world.bytes[0] = 1;
    JET_CHECK(CreatePlayApplication(InitialGameFactory, {}, std::make_unique<InitialFactory>(),
                                    boot, source));
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 18003));
    p.runtime = &runtime;
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(!runtime.CurrentWorld() &&
              runtime.GetStartupStatus().state == EngineRuntime::StartupState::Failed);
    bool release = false;
    for (const auto& event : p.events) {
        if (event[0] == 'E')
            release = true;
        if (release)
            JET_CHECK(event[0] != 'T');
    }
    JET_CHECK(p.reasons[0] == PlayEndReason::Removed &&
              p.reasons[1] == PlayEndReason::StartupFailed);
    JET_CHECK(runtime.FinalizeShutdown());
}
