#include "GameFrameworkTestFixture.h"
#include "PlayLevelManager.h"
#include "TestFramework.h"
#include "LevelManagerTestFixture.h"
#include "PlayComponentTestFixture.h"
#include <thread>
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
using namespace GameFramework::Tests;
using Code = Core::RuntimeResultCode;
struct AccessProbe {
    PlayGame* game = nullptr;
    PlayLevelManager setup, prepare, frame, object;
    bool self = false, visitor = false, thread = false, closed = false, shutdown = false;
};
AccessProbe* accessProbe = nullptr;
JET_TEST("Default manager rejects every operation and preserves copied outputs") {
    PlayLevelManager manager;
    Asset::AssetId asset;
    asset.bytes[0] = 1;
    PlayLevelStatus status;
    status.code = Code::CapacityExceeded;
    PlayStartupStatus startup;
    startup.code = Code::CapacityExceeded;
    PlayContentStatistics stats;
    stats.cpuAllocated = 123;
    PlayContentRetention retention;
    retention.cpuAllocatedBytes = 456;
    PlayLevel level;
    JET_CHECK(manager.OpenLevel(asset).result.Code() == Code::InvalidArgument);
    JET_CHECK(manager.LoadStreamLevel(asset).result.Code() == Code::InvalidArgument);
    JET_CHECK(manager.PreloadStreamLevel(asset).result.Code() == Code::InvalidArgument);
    JET_CHECK(manager.UnloadStreamLevel(asset).result.Code() == Code::InvalidArgument);
    JET_CHECK(manager.LevelStatus(asset, status).Code() == Code::InvalidArgument);
    JET_CHECK(manager.RequestStatus({}, status).Code() == Code::InvalidArgument);
    JET_CHECK(manager.StartupStatus(startup).Code() == Code::InvalidArgument);
    JET_CHECK(manager.GetLevel(asset, level).Code() == Code::InvalidArgument);
    JET_CHECK(manager.GetPersistentLevel(level).Code() == Code::InvalidArgument);
    JET_CHECK(manager.SetLevelVisible(asset, true).Code() == Code::InvalidArgument);
    JET_CHECK(manager.ContentStatistics(stats).Code() == Code::InvalidArgument);
    JET_CHECK(manager.ContentRetention(retention).Code() == Code::InvalidArgument);
    JET_CHECK(manager.TrimContentCache().Code() == Code::InvalidArgument);
    JET_CHECK(status.code == Code::CapacityExceeded && startup.code == Code::CapacityExceeded &&
              stats.cpuAllocated == 123 && retention.cpuAllocatedBytes == 456 &&
              !level.Reference().IsValid());
}
JET_TEST(
    "Manager exact epochs expire between setup Prepare Start frame and object callbacks with immutable thread checks") {
    AccessProbe probe;
    accessProbe = &probe;
    ScriptScenario s;
    s.desc[0].updateEnabled = true;
    s.onSetup = +[](PlayGame& game, ScriptScenario&, PlayWorld) {
        auto& p = *accessProbe;
        p.game = &game;
        p.setup = game.GetLevelManager();
        PlayLevel level;
        JET_CHECK(p.setup.GetPersistentLevel(level));
        JET_CHECK(p.setup.TrimContentCache().Code() == Code::InvalidTransition);
        return Core::RuntimeResult::Success();
    };
    s.onGameFrame = +[](PlayGame& game, ScriptScenario&, float) {
        auto& p = *accessProbe;
        PlayContentStatistics stats;
        JET_CHECK(p.setup.ContentStatistics(stats).Code() == Code::Cancelled);
        JET_CHECK(p.prepare.ContentStatistics(stats).Code() == Code::Cancelled);
        p.frame = game.GetLevelManager();
        JET_CHECK(p.frame.ContentStatistics(stats));
        return Core::RuntimeResult::Success();
    };
    s.onHook = +[](CountedPlayObject& object, HookEvent hook, float, ScriptActor& actor) {
        if (actor.index)
            return Core::RuntimeResult::Success();
        auto& p = *accessProbe;
        PlayContentStatistics stats;
        PlayContentRetention ret;
        ret.cpuAllocatedBytes = 999;
        if (hook == HookEvent::Prepare) {
            JET_CHECK(p.setup.ContentStatistics(stats).Code() == Code::Cancelled);
            JET_CHECK(p.setup.ContentRetention(ret).Code() == Code::Cancelled &&
                      ret.cpuAllocatedBytes == 999);
            p.prepare = object.GetLevelManager();
            JET_CHECK(p.prepare.ContentStatistics(stats) && p.prepare.ContentRetention(ret));
        }
        if (hook == HookEvent::Start) {
            JET_CHECK(p.prepare.ContentStatistics(stats).Code() == Code::Cancelled);
            JET_CHECK(p.prepare.ContentRetention(ret).Code() == Code::Cancelled);
            JET_CHECK(object.GetLevelManager().ContentStatistics(stats) &&
                      object.GetLevelManager().ContentRetention(ret));
        }
        if (hook == HookEvent::Update) {
            JET_CHECK(p.frame.ContentStatistics(stats).Code() == Code::Cancelled);
            p.object = object.GetLevelManager();
            JET_CHECK(p.object.ContentStatistics(stats) && p.object.ContentRetention(ret));
            Code code = Code::Success;
            std::thread worker([&] {
                PlayContentStatistics copy;
                PlayContentRetention rcopy;
                rcopy.cpuAllocatedBytes = 888;
                code = p.object.ContentStatistics(copy).Code();
                if (code == Code::ThreadViolation)
                    code = p.object.ContentRetention(rcopy).Code();
                if (rcopy.cpuAllocatedBytes != 888)
                    code = Code::DataInvalid;
            });
            worker.join();
            JET_CHECK(code == Code::ThreadViolation);
            p.thread = true;
        }
        if (hook == HookEvent::Stop || hook == HookEvent::Release) {
            JET_CHECK(object.GetLevelManager().ContentStatistics(stats).Code() == Code::Cancelled);
            JET_CHECK(object.GetLevelManager().ContentRetention(ret).Code() == Code::Cancelled &&
                      ret.cpuAllocatedBytes == 999);
            JET_CHECK(p.game->GetLevelManager().ContentStatistics(stats).Code() == Code::Cancelled);
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(.01));
    JET_CHECK(probe.thread);
    PlayContentStatistics stats;
    JET_CHECK(probe.object.ContentStatistics(stats).Code() == Code::Cancelled);
    JET_CHECK(probe.game->GetLevelManager().ContentStatistics(stats).Code() ==
              Code::InvalidArgument);
    JET_CHECK(fixture.Close());
    JET_CHECK(probe.object.ContentStatistics(stats).Code() == Code::Cancelled);
}
JET_TEST(
    "Game getter and nested visitors retain the outer object after self-removal and cannot restore command authority") {
    AccessProbe probe;
    accessProbe = &probe;
    ScriptScenario s;
    s.desc[0].updateEnabled = true;
    s.onSetup = +[](PlayGame& game, ScriptScenario&, PlayWorld) {
        accessProbe->game = &game;
        return Core::RuntimeResult::Success();
    };
    s.onHook = +[](CountedPlayObject& object, HookEvent hook, float, ScriptActor& actor) {
        if (actor.index || hook != HookEvent::Update)
            return Core::RuntimeResult::Success();
        auto& p = *accessProbe;
        auto manager = object.GetLevelManager();
        PlayContentStatistics stats;
        JET_CHECK(manager.ContentStatistics(stats));
        auto peer = object.GetWorld().Find<CountedPlayObject>(actor.scenario->refs[1]);
        JET_CHECK(peer && peer.borrow);
        JET_CHECK(peer.borrow.Use([&](CountedPlayObject&) {
            JET_CHECK(p.game->GetLevelManager().ContentStatistics(stats));
            JET_CHECK(object.RequestDestroy());
            JET_CHECK(p.game->GetLevelManager().ContentStatistics(stats).Code() == Code::Cancelled);
            p.visitor = true;
            return Core::RuntimeResult::Success();
        }));
        JET_CHECK(manager.ContentStatistics(stats).Code() == Code::Cancelled);
        JET_CHECK(object.GetLevelManager().ContentStatistics(stats).Code() == Code::Cancelled);
        JET_CHECK(p.game->GetLevelManager().ContentStatistics(stats).Code() == Code::Cancelled);
        p.self = true;
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(.01));
    JET_CHECK(probe.self && probe.visitor);
    JET_CHECK(fixture.Close());
}
JET_TEST("Manager cleanup and session reset cannot refresh previously issued authority") {
    AccessProbe probe;
    accessProbe = &probe;
    ScriptScenario s;
    s.onGameFrame = +[](PlayGame& game, ScriptScenario&, float) {
        PlayContentStatistics stats;
        if (accessProbe->closed)
            JET_CHECK(accessProbe->frame.ContentStatistics(stats).Code() == Code::Cancelled);
        accessProbe->frame = game.GetLevelManager();
        JET_CHECK(accessProbe->frame.ContentStatistics(stats));
        return Core::RuntimeResult::Success();
    };
    s.onClosing = +[](PlayGame& game, ScriptScenario&, PlayEndReason) {
        PlayContentStatistics stats;
        JET_CHECK(game.GetLevelManager().ContentStatistics(stats).Code() ==
                  Code::InvalidTransition);
        accessProbe->closed = true;
        return Core::RuntimeResult::Success();
    };
    s.onShutdown = +[](PlayGame& game, ScriptScenario&) {
        PlayStartupStatus status;
        JET_CHECK(game.GetLevelManager().StartupStatus(status).Code() == Code::InvalidTransition);
        accessProbe->shutdown = true;
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(.01));
    JET_CHECK(ResetScript(fixture, s));
    JET_CHECK(fixture.Host().Tick(.01));
    JET_CHECK(probe.closed && probe.shutdown);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "Candidate manager matrix inherits own-only lookup visibility and denied trim through either getter") {
    ManagerProbe probe;
    probe.action =
        +[](PlayLevelManager manager, ManagerProbe& p, ManagerPhase stage, Asset::AssetId own) {
            PlayContentStatistics stats;
            if (stage == ManagerPhase::Configure) {
                p.configureCode = manager.ContentStatistics(stats).Code();
                return Core::RuntimeResult::Success();
            }
            if (stage != ManagerPhase::Setup && stage != ManagerPhase::Prepare &&
                stage != ManagerPhase::Start && stage != ManagerPhase::Ready)
                return Core::RuntimeResult::Success();
            if (stage == ManagerPhase::Setup) {
                JET_CHECK(p.constructorCode == Code::InvalidTransition &&
                          p.constructorOwnCode == Code::InvalidArgument);
                JET_CHECK(p.constructorManager.ContentStatistics(stats).Code() ==
                          Code::InvalidTransition);
            }
            for (auto levels : {manager, p.game->GetLevelManager()}) {
                PlayLevel level;
                PlayStartupStatus startup;
                PlayLevelStatus status;
                JET_CHECK(levels.ContentStatistics(stats) && levels.StartupStatus(startup));
                JET_CHECK(levels.GetLevel(own, level));
                const auto peer = own == ManagerAsset(1) ? ManagerAsset(2) : ManagerAsset(1);
                const auto before = level.Reference();
                JET_CHECK(levels.GetLevel(peer, level).Code() == Code::InvalidTransition);
                JET_CHECK(level.Reference().index == before.index &&
                          level.Reference().generation == before.generation);
                JET_CHECK(levels.SetLevelVisible(own, false));
                JET_CHECK(levels.SetLevelVisible(peer, true).Code() == Code::InvalidTransition);
                JET_CHECK(levels.TrimContentCache().Code() == Code::InvalidTransition);
                JET_CHECK(levels.LevelStatus(ManagerAsset(5), status) &&
                          status.actual == PlayLevelState::Unloaded);
                auto r = levels.GetPersistentLevel(level);
                JET_CHECK(own == ManagerAsset(1) ? bool(r) : r.Code() == Code::InvalidTransition);
            }
            ++p.calls;
            return Core::RuntimeResult::Success();
        };
    ManagerFixture fixture;
    JET_CHECK(fixture.Open(probe));
    JET_CHECK(probe.configureCode == Code::InvalidTransition);
    fixture.Ready();
    EngineRuntime::LevelRequestReceipt receipt;
    JET_CHECK(fixture.runtime->RequestLevel(1, EngineRuntime::LevelTarget::Active, receipt));
    for (unsigned i = 0; i < 4 && probe.calls < 8; ++i)
        JET_CHECK(fixture.Tick());
    JET_CHECK(probe.calls == 8);
}
JET_TEST(
    "The application-owned production probe rejects a prior manager and token after an actual session replacement") {
    struct ResetWitness final : EngineRuntime::IGameDiagnosticSink {
        bool seen = false;
        void Record(const char* stage, const char* message) noexcept override {
            if (stage && message && std::string_view(stage) == "Play.SessionReset" &&
                std::string_view(message).find("manager=Cancelled;token=NotFound;sameArena=1") !=
                    std::string_view::npos)
                seen = true;
        }
    } witness;
    ManagerProbe probe;
    probe.boot.resourceProbe = true;
    ManagerFixture fixture;
    JET_CHECK(fixture.Open(probe));
    fixture.Ready();
    JET_CHECK(fixture.Tick());
    JET_CHECK(fixture.runtime->FinalizeShutdown());
    fixture.runtime.reset();
    fixture.runtime = std::make_unique<EngineRuntime::EngineRuntime>(MakeTestRuntimeConfig(
        fixture.graphics, *fixture.source, 23901, EngineRuntime::RuntimeFailureInjection{},
        &fixture.bytes, &probe.catalog, Asset::ProjectContentLimits{}, &witness));
    JET_CHECK(fixture.runtime->Initialize({}));
    fixture.Ready();
    JET_CHECK(fixture.Tick() && witness.seen);
    JET_CHECK(fixture.runtime->FinalizeShutdown());
}
JET_TEST(
    "Every candidate content intent is staged across setup Prepare Start Ready and cancels on rollback") {
    for (auto stage :
         {ManagerPhase::Setup, ManagerPhase::Prepare, ManagerPhase::Start, ManagerPhase::Ready})
        for (unsigned kind = 0; kind < 4; ++kind)
            for (bool rollback : {false, true}) {
                ManagerProbe probe;
                probe.commandPhase = stage;
                probe.commandKind = kind;
                probe.failCandidate = rollback;
                probe.action = +[](PlayLevelManager levels, ManagerProbe& p, ManagerPhase current,
                                   Asset::AssetId own) {
                    if (current != p.commandPhase || own != ManagerAsset(3) || p.issued)
                        return Core::RuntimeResult::Success();
                    auto result = p.commandKind == 0   ? levels.OpenLevel(ManagerAsset(1))
                                  : p.commandKind == 1 ? levels.LoadStreamLevel(ManagerAsset(4))
                                  : p.commandKind == 2 ? levels.PreloadStreamLevel(ManagerAsset(4))
                                                       : levels.UnloadStreamLevel(ManagerAsset(2));
                    JET_CHECK(result && result.disposition == PlayContentDisposition::Accepted);
                    p.command = result.operation;
                    p.issued = true;
                    PlayLevelStatus status;
                    JET_CHECK(levels.RequestStatus(p.command, status));
                    JET_CHECK(status.state == PlayContentState::Queued ||
                              status.state == PlayContentState::Running);
                    JET_CHECK(p.prepares[4] == 0 && p.populates[4] == 0);
                    JET_CHECK(levels.LevelStatus(ManagerAsset(2), status) &&
                              status.actual == PlayLevelState::Active &&
                              status.target == PlayLevelState::Active);
                    return Core::RuntimeResult::Success();
                };
                ManagerFixture fixture;
                JET_CHECK(fixture.Open(probe));
                fixture.Ready();
                EngineRuntime::LevelRequestReceipt receipt;
                JET_CHECK(
                    fixture.runtime->RequestLevel(1, EngineRuntime::LevelTarget::Active, receipt));
                JET_CHECK(fixture.Tick());
                auto old = fixture.runtime->CurrentWorld()->Id();
                JET_CHECK(
                    fixture.runtime->RequestLevel(2, EngineRuntime::LevelTarget::Active, receipt));
                for (unsigned i = 0; i < 4 && !probe.issued; ++i)
                    JET_CHECK(fixture.Tick());
                JET_CHECK(probe.issued && probe.prepares[4] == 0 && probe.populates[4] == 0);
                JET_CHECK(fixture.runtime->CurrentWorld()->Id() == old);
                EngineRuntime::LevelOperationStatus status;
                auto id = probe.command;
                for (unsigned i = 0; i < 8; ++i) {
                    JET_CHECK(fixture.runtime->LevelStatus(
                        {id.domain, id.world, id.attempt, id.slot, id.generation}, status));
                    if (status.state == EngineRuntime::ContentOperationState::Succeeded ||
                        status.state == EngineRuntime::ContentOperationState::Cancelled)
                        break;
                    JET_CHECK(fixture.Tick());
                }
                JET_CHECK(status.state == (rollback
                                               ? EngineRuntime::ContentOperationState::Cancelled
                                               : EngineRuntime::ContentOperationState::Succeeded));
                if (rollback) {
                    JET_CHECK(probe.prepares[4] == 0 && probe.populates[4] == 0 &&
                              fixture.runtime->CurrentWorld()->Id() == old);
                    JET_CHECK(fixture.runtime->LevelStatus(1, status) &&
                              status.actual == EngineRuntime::LevelActualState::Active);
                }
            }
}
JET_TEST(
    "Manager component cleanup ceilings remain closed after component-aware epoch reserve exhaustion") {
    ComponentScenario s;
    PlayLevelManager saved;
    unsigned terminal = 0;
    struct Control {
        PlayLevelManager* saved;
        unsigned* terminal;
    };
    Control control{&saved, &terminal};
    s.context = &control;
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "manager";
        d.updateEnabled = true;
        return b.AddComponent<TestComponent>(d, s).result;
    };
    s.componentHook = +[](PlayComponent& c, ComponentScenario& s, unsigned h, float) {
        auto& control = *static_cast<Control*>(s.context);
        if (h == 1)
            *control.saved = c.GetLevelManager();
        if (h >= 3) {
            PlayContentStatistics stats;
            stats.cpuAllocated = 123;
            JET_CHECK(control.saved->ContentStatistics(stats).Code() == Code::Cancelled);
            JET_CHECK(!c.GetLevelManager().ContentStatistics(stats) &&
                      !s.game->GetLevelManager().ContentStatistics(stats) &&
                      stats.cpuAllocated == 123);
            ++*control.terminal;
        }
        return Core::RuntimeResult::Success();
    };
    PlayLimits limits;
    limits.maxObjects = 1;
    limits.maxComponents = 2;
    limits.maxLevels = 0;
    limits.maxInvocationEpoch = 22;
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s, limits));
    JET_CHECK(!f.Host().Tick(.01) && terminal == 2);
    JET_CHECK(f.Close() && terminal == 2);
}
}
