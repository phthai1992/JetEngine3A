#include "LevelManagerTestFixture.h"
namespace JetEngine::GameFramework::Tests {
ManagerProbe* activeManagerProbe = nullptr;
JET_OBJECT_IMPL_NO_FACTORY(ManagerActor, PlayObject)
}
namespace {
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;
using Code = Core::RuntimeResultCode;
bool SameToken(PlayContentRequestId a, PlayContentRequestId b) {
    return a.domain == b.domain && a.world == b.world && a.attempt == b.attempt &&
           a.slot == b.slot && a.generation == b.generation;
}
Core::RuntimeResult ExerciseAll(PlayLevelManager levels, ManagerProbe& p, ManagerPhase stage,
                                Asset::AssetId asset) {
    if (p.finished || stage != (p.objectIssuer ? ManagerPhase::Update : ManagerPhase::Frame) ||
        (p.objectIssuer && asset != ManagerAsset(1)))
        return Core::RuntimeResult::Success();
    PlayContentStatistics stats;
    PlayStartupStatus startup;
    PlayLevel root, level;
    PlayLevelStatus status;
    JET_CHECK(levels.ContentStatistics(stats));
    JET_CHECK(levels.StartupStatus(startup));
    JET_CHECK(startup.rootKind == PlayContentRootKind::LevelDocument && !startup.world.IsValid() &&
              startup.level == ManagerAsset(1));
    JET_CHECK(levels.GetPersistentLevel(root));
    JET_CHECK(levels.GetLevel(ManagerAsset(1), level));
    if (p.phase == 0) {
        for (unsigned kind = 0; kind < 4; ++kind) {
            auto call = [&](Asset::AssetId id) {
                return kind == 0   ? levels.OpenLevel(id)
                       : kind == 1 ? levels.LoadStreamLevel(id)
                       : kind == 2 ? levels.PreloadStreamLevel(id)
                                   : levels.UnloadStreamLevel(id);
            };
            JET_CHECK(call({}).result.Code() == Code::InvalidArgument);
            JET_CHECK(call(ManagerAsset(6)).result.Code() == Code::InvalidArgument);
            JET_CHECK(call(ManagerAsset(9)).result.Code() == Code::NotFound);
        }
        JET_CHECK(levels.UnloadStreamLevel(ManagerAsset(1)).result.Code() ==
                  Code::InvalidTransition);
        JET_CHECK(levels.LoadStreamLevel(ManagerAsset(1)).disposition ==
                  PlayContentDisposition::AlreadyAtTarget);
        JET_CHECK(levels.PreloadStreamLevel(ManagerAsset(1)).disposition ==
                  PlayContentDisposition::AlreadyAtTarget);
        JET_CHECK(levels.LevelStatus(ManagerAsset(5), status) &&
                  status.actual == PlayLevelState::Unloaded && status.asset == ManagerAsset(5));
        JET_CHECK(levels.UnloadStreamLevel(ManagerAsset(5)).disposition ==
                  PlayContentDisposition::AlreadyAtTarget);
        status.code = Code::CapacityExceeded;
        JET_CHECK(levels.LevelStatus(Asset::AssetId{}, status).Code() == Code::InvalidArgument &&
                  status.code == Code::CapacityExceeded);
        JET_CHECK(levels.LevelStatus(ManagerAsset(6), status).Code() == Code::InvalidArgument &&
                  status.code == Code::CapacityExceeded);
        JET_CHECK(levels.LevelStatus(ManagerAsset(9), status).Code() == Code::NotFound &&
                  status.code == Code::CapacityExceeded);
        JET_CHECK(levels.RequestStatus({}, status).Code() == Code::InvalidArgument &&
                  status.code == Code::CapacityExceeded);
        auto old = level.Reference();
        JET_CHECK(levels.GetLevel(ManagerAsset(2), level).Code() == Code::NotFound);
        JET_CHECK(level.Reference().index == old.index &&
                  level.Reference().generation == old.generation);
        auto loaded = levels.LoadStreamLevel(ManagerAsset(2));
        JET_CHECK(loaded && loaded.disposition == PlayContentDisposition::Accepted);
        p.load = loaded.operation;
        auto stronger = levels.PreloadStreamLevel(ManagerAsset(2));
        JET_CHECK(stronger && stronger.disposition == PlayContentDisposition::Coalesced &&
                  SameToken(stronger.operation, p.load));
        ++p.phase;
    } else if (p.phase == 1) {
        JET_CHECK(levels.RequestStatus(p.load, status));
        JET_CHECK(status.state == PlayContentState::Succeeded &&
                  status.kind == PlayContentOperationKind::LoadStreamLevel &&
                  status.asset == ManagerAsset(2));
        JET_CHECK(levels.GetLevel(ManagerAsset(2), level));
        JET_CHECK(levels.SetLevelVisible(ManagerAsset(2), false));
        JET_CHECK(levels.TrimContentCache());
        auto removed = levels.UnloadStreamLevel(ManagerAsset(2));
        JET_CHECK(removed);
        p.unload = removed.operation;
        ++p.phase;
    } else if (p.phase == 2) {
        JET_CHECK(levels.LevelStatus(ManagerAsset(2), status));
        if (status.actual != PlayLevelState::Unloaded)
            return Core::RuntimeResult::Success();
        JET_CHECK(levels.RequestStatus(p.unload, status) &&
                  status.kind == PlayContentOperationKind::UnloadStreamLevel);
        auto prepared = levels.PreloadStreamLevel(ManagerAsset(3));
        JET_CHECK(prepared);
        p.preload = prepared.operation;
        ++p.phase;
    } else if (p.phase == 3) {
        JET_CHECK(levels.RequestStatus(p.preload, status));
        if (status.state == PlayContentState::Queued || status.state == PlayContentState::Running)
            return Core::RuntimeResult::Success();
        JET_CHECK(status.actual == PlayLevelState::Loaded &&
                  status.kind == PlayContentOperationKind::PreloadStreamLevel);
        JET_CHECK(levels.GetLevel(ManagerAsset(3), level).Code() == Code::NotFound);
        JET_CHECK(levels.UnloadStreamLevel(ManagerAsset(3)));
        auto opened = levels.OpenLevel(ManagerAsset(1));
        JET_CHECK(opened);
        p.opened = opened.operation;
        ++p.phase;
    } else {
        JET_CHECK(levels.RequestStatus(p.opened, status));
        if (status.state == PlayContentState::Queued || status.state == PlayContentState::Running)
            return Core::RuntimeResult::Success();
        JET_CHECK(status.state == PlayContentState::Succeeded &&
                  status.kind == PlayContentOperationKind::OpenLevel);
        JET_CHECK(levels.RequestStatus(p.load, status) &&
                  status.state == PlayContentState::Succeeded);
        p.finished = true;
    }
    return Core::RuntimeResult::Success();
}
JET_TEST(
    "All manager members route identical receipts observations and output errors from game and object callbacks") {
    for (bool object : {false, true}) {
        ManagerProbe probe;
        probe.objectIssuer = object;
        probe.action = ExerciseAll;
        ManagerFixture fixture;
        JET_CHECK(fixture.Open(probe));
        for (unsigned i = 0; i < 16 && !probe.finished; ++i) {
            auto r = fixture.Tick();
            if (!r)
                throw std::runtime_error(probe.failure.empty() ? r.Message() : probe.failure);
        }
        JET_CHECK(probe.finished && probe.phase == 4);
    }
}
JET_TEST(
    "Worldless game manager observes failure and opens recovery while all World operations reject") {
    ManagerProbe probe;
    probe.failStartup = true;
    probe.action = +[](PlayLevelManager levels, ManagerProbe& p, ManagerPhase stage,
                       Asset::AssetId) {
        if (stage != ManagerPhase::Frame || p.finished)
            return Core::RuntimeResult::Success();
        PlayStartupStatus startup;
        PlayContentStatistics stats;
        PlayLevelStatus status;
        PlayLevel level;
        JET_CHECK(levels.StartupStatus(startup) && levels.ContentStatistics(stats));
        if (p.phase == 0) {
            JET_CHECK(startup.state == PlayStartupState::Failed);
            JET_CHECK(levels.LevelStatus(ManagerAsset(1), status).Code() ==
                      Code::InvalidTransition);
            JET_CHECK(levels.GetLevel(ManagerAsset(1), level).Code() == Code::InvalidTransition);
            JET_CHECK(levels.GetPersistentLevel(level).Code() == Code::InvalidTransition);
            JET_CHECK(levels.LoadStreamLevel(ManagerAsset(2)).result.Code() ==
                      Code::InvalidTransition);
            JET_CHECK(levels.PreloadStreamLevel(ManagerAsset(2)).result.Code() ==
                      Code::InvalidTransition);
            JET_CHECK(levels.UnloadStreamLevel(ManagerAsset(2)).result.Code() ==
                      Code::InvalidTransition);
            JET_CHECK(levels.SetLevelVisible(ManagerAsset(2), false).Code() ==
                      Code::InvalidTransition);
            JET_CHECK(levels.TrimContentCache().Code() == Code::InvalidTransition);
            JET_CHECK(levels.RequestStatus(p.startup, status) &&
                      status.state == PlayContentState::Failed);
            p.load = p.startup;
            p.retained = levels;
            p.failStartup = false;
            auto opened = levels.OpenLevel(ManagerAsset(1));
            JET_CHECK(opened);
            p.opened = opened.operation;
            ++p.phase;
        } else {
            JET_CHECK(p.retained.ContentStatistics(stats).Code() == Code::Cancelled);
            JET_CHECK(startup.state == PlayStartupState::Ready && levels.GetPersistentLevel(level));
            JET_CHECK(levels.RequestStatus(p.load, status) &&
                      status.state == PlayContentState::Failed);
            p.finished = true;
        }
        return Core::RuntimeResult::Success();
    };
    ManagerFixture fixture;
    JET_CHECK(fixture.Open(probe));
    for (unsigned i = 0; i < 12 && !probe.finished; ++i)
        JET_CHECK(fixture.Tick());
    JET_CHECK(probe.finished);
}
JET_TEST(
    "Manager dynamic data-only preparation discard and minimum Active work identically for both issuers") {
    for (bool object : {false, true}) {
        ManagerProbe probe;
        probe.objectIssuer = object;
        probe.action = +[](PlayLevelManager levels, ManagerProbe& p, ManagerPhase stage,
                           Asset::AssetId asset) {
            if (stage == ManagerPhase::Stop || stage == ManagerPhase::Release ||
                stage == ManagerPhase::Closing || stage == ManagerPhase::Shutdown) {
                JET_CHECK(!levels.PreloadStreamLevel(ManagerAsset(5)));
                JET_CHECK(!levels.SetLevelVisible(ManagerAsset(5), false));
                return Core::RuntimeResult::Success();
            }
            if (p.finished ||
                stage != (p.objectIssuer ? ManagerPhase::Update : ManagerPhase::Frame) ||
                (p.objectIssuer && asset != ManagerAsset(1)))
                return Core::RuntimeResult::Success();
            PlayLevelStatus status;
            PlayLevel level;
            if (p.phase == 0) {
                auto r = levels.PreloadStreamLevel(ManagerAsset(5));
                JET_CHECK(r);
                p.preload = r.operation;
                p.retained = levels;
                ++p.phase;
            } else if (p.phase == 1) {
                JET_CHECK(levels.RequestStatus(p.preload, status) &&
                          status.actual == PlayLevelState::Loaded &&
                          status.kind == PlayContentOperationKind::PreloadStreamLevel);
                JET_CHECK(p.prepares[5] == 1 && p.populates[5] == 0 && p.stops[5] == 0 &&
                          p.releases[5] == 0);
                JET_CHECK(levels.GetLevel(ManagerAsset(5), level).Code() == Code::NotFound);
                JET_CHECK(levels.SetLevelVisible(ManagerAsset(5), false).Code() == Code::NotFound);
                JET_CHECK(p.retained.PreloadStreamLevel(ManagerAsset(5)).result.Code() ==
                          Code::Cancelled);
                auto r = levels.UnloadStreamLevel(ManagerAsset(5));
                JET_CHECK(r);
                p.unload = r.operation;
                JET_CHECK(levels.PreloadStreamLevel(ManagerAsset(5)).result.Code() ==
                          Code::InvalidTransition);
                ++p.phase;
            } else if (p.phase == 2) {
                JET_CHECK(levels.RequestStatus(p.unload, status) &&
                          status.state == PlayContentState::Succeeded);
                JET_CHECK(p.populates[5] == 0 && p.stops[5] == 0 && p.releases[5] == 0);
                auto r = levels.PreloadStreamLevel(ManagerAsset(5));
                JET_CHECK(r);
                p.preload = r.operation;
                ++p.phase;
            } else if (p.phase == 3) {
                JET_CHECK(levels.RequestStatus(p.preload, status) &&
                          status.actual == PlayLevelState::Loaded);
                auto r = levels.LoadStreamLevel(ManagerAsset(5));
                JET_CHECK(r);
                p.load = r.operation;
                auto minimum = levels.PreloadStreamLevel(ManagerAsset(5));
                JET_CHECK(minimum && SameToken(minimum.operation, p.load) &&
                          minimum.disposition == PlayContentDisposition::Coalesced);
                ++p.phase;
            } else {
                JET_CHECK(levels.RequestStatus(p.load, status) &&
                          status.actual == PlayLevelState::Active &&
                          status.kind == PlayContentOperationKind::LoadStreamLevel);
                JET_CHECK(p.prepares[5] == 2 && p.populates[5] == 1 && p.stops[5] == 0 &&
                          p.releases[5] == 0);
                JET_CHECK(levels.GetLevel(ManagerAsset(5), level));
                JET_CHECK(levels.PreloadStreamLevel(ManagerAsset(5)).disposition ==
                          PlayContentDisposition::AlreadyAtTarget);
                p.finished = true;
            }
            return Core::RuntimeResult::Success();
        };
        ManagerFixture fixture;
        JET_CHECK(fixture.Open(probe));
        for (unsigned i = 0; i < 16 && !probe.finished; ++i)
            JET_CHECK(fixture.Tick());
        JET_CHECK(probe.finished);
        JET_CHECK(fixture.runtime->FinalizeShutdown());
        JET_CHECK(probe.stops[5] == 1 && probe.releases[5] == 1);
    }
}
JET_TEST(
    "Manager old World-root mode rejects Level opening without reinterpreting the World asset") {
    ManagerProbe probe;
    probe.boot.rootKind = EngineRuntime::ContentRootKind::WorldDocument;
    probe.boot.world = ManagerAsset(6);
    probe.boot.level = {};
    probe.action =
        +[](PlayLevelManager levels, ManagerProbe& p, ManagerPhase stage, Asset::AssetId) {
            if (stage == ManagerPhase::Frame) {
                JET_CHECK(levels.OpenLevel(ManagerAsset(1)).result.Code() == Code::Unsupported);
                PlayStartupStatus status;
                JET_CHECK(levels.StartupStatus(status) && status.world == ManagerAsset(6) &&
                          !status.level.IsValid());
                p.finished = true;
            }
            return Core::RuntimeResult::Success();
        };
    ManagerFixture fixture;
    JET_CHECK(fixture.Open(probe));
    fixture.Ready();
    JET_CHECK(probe.finished);
}
void VerifyConfigureFailure() {
    ManagerProbe probe;
    probe.action = +[](PlayLevelManager, ManagerProbe&, ManagerPhase stage, Asset::AssetId) {
        if (stage == ManagerPhase::Configure)
            throw std::runtime_error("Injected configure failure");
        return Core::RuntimeResult::Success();
    };
    ManagerFixture fixture;
    JET_CHECK(!fixture.Open(probe));
    JET_CHECK(!fixture.runtime->CurrentWorld());
    JET_CHECK(fixture.runtime->Objects().AliveCount() == 0);
    JET_CHECK(fixture.runtime->FinalizeShutdown());
}
JET_CHILD_PROBE("manager-configure-failure") {
    VerifyConfigureFailure();
}
JET_TEST(
    "Deferred content Configure failure releases the application lease before safe final shutdown") {
    VerifyConfigureFailure();
}
}
