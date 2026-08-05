#include "TestFramework.h"

#include "FoundationHostLifecyclePolicy.h"

namespace {

using namespace JetEngine;
using Launcher::Private::FoundationHostLifecyclePolicy;
using Launcher::Private::FoundationHostPlatform;
using Launcher::Private::FoundationReloadKind;

JET_TEST("Android host policy preserves a session across full surface recreation") {
    FoundationHostLifecyclePolicy policy(FoundationHostPlatform::Android);
    JET_CHECK(!policy.CanDraw());
    JET_CHECK(policy.CommitSessionInitialized(7001));
    JET_CHECK(policy.SessionGeneration() == 1);
    JET_CHECK(policy.WorldId() == 7001);
    JET_CHECK(!policy.CanDraw());

    JET_CHECK(policy.ClassifyLoad(FoundationReloadKind::All) ==
              Application::ReloadReason::InitialLoad);
    JET_CHECK(policy.CommitSurfaceLoaded());
    JET_CHECK(policy.CanDraw());
    JET_CHECK(policy.SurfaceGeneration() == 1);

    JET_CHECK(policy.ClassifyUnload(FoundationReloadKind::All) ==
              Application::ReloadReason::SurfaceRecreated);
    JET_CHECK(policy.BeginSurfaceUnload());
    JET_CHECK(!policy.CanDraw());
    JET_CHECK(policy.SessionGeneration() == 1);
    JET_CHECK(policy.WorldId() == 7001);
    JET_CHECK(policy.SurfaceGeneration() == 1);

    JET_CHECK(policy.ClassifyLoad(FoundationReloadKind::All) ==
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

JET_TEST("Host policy keeps Windows shutdown classification and guards draw") {
    FoundationHostLifecyclePolicy policy(FoundationHostPlatform::Windows);
    JET_CHECK(policy.CommitSessionInitialized(8001));
    JET_CHECK(policy.ClassifyLoad(FoundationReloadKind::All) ==
              Application::ReloadReason::InitialLoad);
    JET_CHECK(policy.CommitSurfaceLoaded());
    JET_CHECK(policy.CanDraw());
    JET_CHECK(policy.ClassifyUnload(FoundationReloadKind::Resize) ==
              Application::ReloadReason::Resize);
    JET_CHECK(policy.ClassifyUnload(FoundationReloadKind::RenderTarget) ==
              Application::ReloadReason::RenderTargetChange);
    JET_CHECK(policy.ClassifyUnload(FoundationReloadKind::All) ==
              Application::ReloadReason::Shutdown);
    JET_CHECK(policy.BeginSurfaceUnload());
    JET_CHECK(!policy.CanDraw());
}

} // namespace
