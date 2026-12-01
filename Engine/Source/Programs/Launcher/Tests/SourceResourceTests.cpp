#include "../Private/LauncherProjectBootstrap.h"
#include "TestFramework.h"
using namespace JetEngine;
JET_TEST("Source plan reservation deducts four MiB without changing legacy allowance") {
    Asset::ProjectContentLimits limits;
    limits.maxCpuBytes = 160ULL * 1024 * 1024;
    JET_CHECK(Launcher::Private::ReserveSourceResources({}, limits));
    JET_CHECK(limits.maxCpuBytes == 160ULL * 1024 * 1024);
    JET_CHECK(Launcher::Private::ReserveSourceResources({4ULL * 1024 * 1024}, limits));
    JET_CHECK(limits.maxCpuBytes == 156ULL * 1024 * 1024);
    limits.maxCpuBytes = 60ULL * 1024 * 1024;
    JET_CHECK(Launcher::Private::ReserveSourceResources({4ULL * 1024 * 1024}, limits));
    JET_CHECK(limits.maxCpuBytes == 56ULL * 1024 * 1024);
    auto prior = limits.maxCpuBytes;
    JET_CHECK(!Launcher::Private::ReserveSourceResources({5ULL * 1024 * 1024}, limits));
    JET_CHECK(limits.maxCpuBytes == prior);
    limits.maxCpuBytes = 1;
    JET_CHECK(!Launcher::Private::ReserveSourceResources({4ULL * 1024 * 1024}, limits));
    JET_CHECK(limits.maxCpuBytes == 1);
}
namespace {
EngineRuntime::SourceBootOptions observedBoot;
unsigned bootCalls = 0;
Core::RuntimeResult ObserveBoot(const EngineRuntime::SourceBootOptions& boot,
                                Core::Owned<EngineRuntime::IGameInstanceSource>&) {
    observedBoot = boot;
    ++bootCalls;
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Test.Boot",
                                        "Observed", Core::RuntimeResultSeverity::Recoverable);
}
}
JET_TEST(
    "Launcher forwards explicit Level boot identity and rejects mixed deferred roots before calling the factory") {
    EngineRuntime::SourceBootOptions boot;
    boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
    boot.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
    boot.level.bytes[0] = 7;
    Asset::ProjectContentDesc catalog;
    boot.catalog = &catalog;
    boot.resourceProbe = true;
    Core::Owned<EngineRuntime::IGameInstanceSource> output;
    bootCalls = 0;
    auto r = Launcher::Private::CreateLauncherApplicationSource(&ObserveBoot, boot, output);
    JET_CHECK(r.Code() == Core::RuntimeResultCode::GameFailure && bootCalls == 1 && !output);
    JET_CHECK(observedBoot.rootKind == boot.rootKind && observedBoot.level == boot.level &&
              !observedBoot.world.IsValid() && observedBoot.catalog == &catalog &&
              observedBoot.resourceProbe);
    boot.world = boot.level;
    r = Launcher::Private::CreateLauncherApplicationSource(&ObserveBoot, boot, output);
    JET_CHECK(r.Code() == Core::RuntimeResultCode::InvalidArgument && bootCalls == 1 && !output);
}
JET_TEST(
    "Launcher component probe defaults off forwards independently and rejects conflicting probes before factory entry") {
    EngineRuntime::SourceBootOptions boot;
    JET_CHECK(!boot.componentProbe && !boot.resourceProbe);
    boot.componentProbe = true;
    bootCalls = 0;
    Core::Owned<EngineRuntime::IGameInstanceSource> output;
    auto r = Launcher::Private::CreateLauncherApplicationSource(&ObserveBoot, boot, output);
    JET_CHECK(r.Code() == Core::RuntimeResultCode::GameFailure && bootCalls == 1 &&
              observedBoot.componentProbe && !observedBoot.resourceProbe && !output);
    boot.resourceProbe = true;
    r = Launcher::Private::CreateLauncherApplicationSource(&ObserveBoot, boot, output);
    JET_CHECK(r.Code() == Core::RuntimeResultCode::InvalidArgument && bootCalls == 1 && !output);
    boot.resourceProbe = false;
    boot.componentProbe = false;
    boot.meshModelProbe = true;
    r = Launcher::Private::CreateLauncherApplicationSource(&ObserveBoot, boot, output);
    JET_CHECK(r.Code() == Core::RuntimeResultCode::GameFailure && bootCalls == 2 &&
              observedBoot.meshModelProbe && !observedBoot.componentProbe && !output);
    boot.componentProbe = true;
    r = Launcher::Private::CreateLauncherApplicationSource(&ObserveBoot, boot, output);
    JET_CHECK(r.Code() == Core::RuntimeResultCode::InvalidArgument && bootCalls == 2 && !output);
}
