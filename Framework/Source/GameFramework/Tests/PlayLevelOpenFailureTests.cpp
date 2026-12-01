#include "SceneComponent.h"
#include "LevelManagerTestFixture.h"
#include <algorithm>
#include <vector>
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;
namespace {
// Fault injection at the author callbacks, using the real leased adapter/runtime.
struct OpenFault {
    ManagerPhase stage = ManagerPhase::Frame;
    bool armed = false;
    unsigned failures = 0;
    std::vector<ManagerPhase> cleanup;
};
OpenFault* fault = nullptr;
Core::RuntimeResult FaultAction(PlayLevelManager manager, ManagerProbe& p, ManagerPhase stage,
                                Asset::AssetId) {
    if (stage == ManagerPhase::Closing || stage == ManagerPhase::Stop ||
        stage == ManagerPhase::Release) {
        fault->cleanup.push_back(stage);
        PlayContentStatistics stats;
        JET_CHECK(!manager.ContentStatistics(stats));
    }
    if (fault->armed && stage == fault->stage) {
        fault->armed = false;
        ++fault->failures;
        throw std::runtime_error("Injected open lifecycle fault");
    }
    if (stage == ManagerPhase::Frame)
        ++p.calls;
    return Core::RuntimeResult::Success();
}
void VerifyOpenFaults() {
    for (auto stage :
         {ManagerPhase::Constructor, ManagerPhase::Setup, ManagerPhase::Prepare,
          ManagerPhase::Start, ManagerPhase::Ready, ManagerPhase::Stop, ManagerPhase::Release}) {
        ManagerProbe p;
        p.initialRequired = 3;
        OpenFault f;
        fault = &f;
        p.action = FaultAction;
        ManagerFixture fixture;
        JET_CHECK(fixture.Open(p));
        fixture.Ready();
        auto old = fixture.runtime->CurrentWorld()->Id();
        f.stage = stage;
        f.armed = true;
        EngineRuntime::LevelRequestReceipt receipt;
        JET_CHECK(fixture.runtime->RequestOpenLevel(ManagerAsset(1), receipt));
        JET_CHECK(fixture.Tick());
        JET_CHECK(f.failures == 1);
        auto count = p.populates[1];
        for (unsigned i = 0; i < 3; ++i)
            JET_CHECK(fixture.Tick());
        JET_CHECK(p.populates[1] == count);
        bool released = false;
        for (auto event : f.cleanup) {
            if (event == ManagerPhase::Closing)
                released = false;
            if (event == ManagerPhase::Release)
                released = true;
            if (event == ManagerPhase::Stop)
                JET_CHECK(!released);
        }
        JET_CHECK(!fixture.runtime->CurrentWorld());
        JET_CHECK(fixture.runtime->CanTick());
        JET_CHECK(fixture.runtime->RequestOpenLevel(ManagerAsset(1), receipt));
        JET_CHECK(fixture.Tick());
        JET_CHECK(fixture.runtime->CurrentWorld() && fixture.runtime->CurrentWorld()->Id() != old);
        JET_CHECK(fixture.runtime->Objects().AliveCount() == 6);
    }
}
JET_TEST(
    "Direct replacement lifecycle faults run each hook once and all Stop passes precede Release") {
    VerifyOpenFaults();
}
JET_CHILD_PROBE("level-open-faults") {
    VerifyOpenFaults();
}
JET_TEST(
    "Same-main replacement expires old World object and manager borrows while preserving game session state") {
    ManagerProbe p;
    OpenFault f;
    fault = &f;
    p.action = +[](PlayLevelManager manager, ManagerProbe& p, ManagerPhase stage, Asset::AssetId) {
        if (stage == ManagerPhase::Frame && !p.finished) {
            PlayLevel level;
            JET_CHECK(manager.GetPersistentLevel(level));
            if (!p.phase) {
                p.retained = manager;
                auto r = manager.OpenLevel(ManagerAsset(1));
                JET_CHECK(r);
                p.opened = r.operation;
                ++p.phase;
            } else {
                PlayContentStatistics stats;
                JET_CHECK(p.retained.ContentStatistics(stats).Code() ==
                          Core::RuntimeResultCode::Cancelled);
                PlayLevelStatus status;
                JET_CHECK(manager.RequestStatus(p.opened, status) &&
                          status.state == PlayContentState::Succeeded);
                p.finished = true;
            }
        }
        return Core::RuntimeResult::Success();
    };
    ManagerFixture fixture;
    JET_CHECK(fixture.Open(p));
    auto* game = p.game;
    for (unsigned i = 0; i < 6 && !p.finished; ++i)
        JET_CHECK(fixture.Tick());
    JET_CHECK(p.finished && p.game == game && p.stops[1] == 1 && p.releases[1] == 1);
}
}
