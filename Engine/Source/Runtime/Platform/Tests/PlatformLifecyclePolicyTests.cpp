#include "TestFramework.h"

#include "PlatformLifecyclePolicy.h"

namespace {

using namespace JetEngine;
using Platform::PlatformKind;
using Platform::PlatformLifecyclePolicy;
using Platform::PlatformReloadKind;

JET_TEST("Platform lifecycle deferred init does not manufacture World readiness") {
    PlatformLifecyclePolicy policy(PlatformKind::Windows);
    JET_CHECK(!policy.CommitSessionInitialized(0));
    JET_CHECK(policy.CommitSessionInitialized(0, true));
    JET_CHECK(policy.WorldId() == 0 && policy.SessionGeneration() == 1);
    JET_CHECK(policy.CommitSurfaceLoaded());
    JET_CHECK(policy.CanDraw());
    JET_CHECK(policy.ObserveWorldIdentity(9100));
    JET_CHECK(policy.WorldId() == 9100);
}

JET_TEST("Platform lifecycle Android policy preserves session across full surface recreation") {
    PlatformLifecyclePolicy policy(PlatformKind::Android);
    JET_CHECK(!policy.CanDraw());
    JET_CHECK(policy.CommitSessionInitialized(7001));
    JET_CHECK(policy.SessionGeneration() == 1);
    JET_CHECK(policy.WorldId() == 7001);
    JET_CHECK(!policy.CanDraw());

    JET_CHECK(policy.ClassifyLoad(PlatformReloadKind::All) ==
              Application::ReloadReason::InitialLoad);
    JET_CHECK(policy.CommitSurfaceLoaded());
    JET_CHECK(policy.CanDraw());
    JET_CHECK(policy.SurfaceGeneration() == 1);

    JET_CHECK(policy.ClassifyUnload(PlatformReloadKind::All) ==
              Application::ReloadReason::SurfaceRecreated);
    JET_CHECK(policy.BeginSurfaceUnload());
    JET_CHECK(!policy.CanDraw());
    JET_CHECK(policy.SessionGeneration() == 1);
    JET_CHECK(policy.WorldId() == 7001);
    JET_CHECK(policy.SurfaceGeneration() == 1);

    JET_CHECK(policy.ClassifyLoad(PlatformReloadKind::All) ==
              Application::ReloadReason::SurfaceRecreated);
    JET_CHECK(policy.CommitSurfaceLoaded());
    JET_CHECK(policy.CanDraw());
    JET_CHECK(policy.SurfaceGeneration() == 2);
    JET_CHECK(policy.SessionGeneration() == 1);
    JET_CHECK(policy.WorldId() == 7001);

    JET_CHECK(policy.CommitFinalExit());
    JET_CHECK(policy.FinalExitCommitted());
    JET_CHECK(!policy.CanDraw());
    JET_CHECK(policy.CommitFinalExit());
}

JET_TEST("Platform lifecycle keeps Windows shutdown classification and guards draw") {
    PlatformLifecyclePolicy policy(PlatformKind::Windows);
    JET_CHECK(policy.CommitSessionInitialized(8001));
    JET_CHECK(policy.ClassifyLoad(PlatformReloadKind::All) ==
              Application::ReloadReason::InitialLoad);
    JET_CHECK(policy.CommitSurfaceLoaded());
    JET_CHECK(policy.CanDraw());
    JET_CHECK(policy.ClassifyUnload(PlatformReloadKind::Resize) ==
              Application::ReloadReason::Resize);
    JET_CHECK(policy.ClassifyUnload(PlatformReloadKind::RenderTarget) ==
              Application::ReloadReason::RenderTargetChange);
    JET_CHECK(policy.ClassifyUnload(PlatformReloadKind::All) ==
              Application::ReloadReason::Shutdown);
    JET_CHECK(policy.BeginSurfaceUnload());
    JET_CHECK(!policy.CanDraw());
}

} // namespace
