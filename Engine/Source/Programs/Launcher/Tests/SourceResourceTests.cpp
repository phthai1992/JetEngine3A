#include "../Private/LauncherProjectBootstrap.h"
#include "TestFramework.h"
using namespace JetEngine;
JET_TEST("Source plan reservation deducts four MiB without changing legacy allowance"){
 Asset::ProjectContentLimits limits;limits.maxCpuBytes=160ULL*1024*1024;
 JET_CHECK(Launcher::Private::ReserveSourceResources({},limits));JET_CHECK(limits.maxCpuBytes==160ULL*1024*1024);
 JET_CHECK(Launcher::Private::ReserveSourceResources({4ULL*1024*1024},limits));JET_CHECK(limits.maxCpuBytes==156ULL*1024*1024);
 limits.maxCpuBytes=60ULL*1024*1024;JET_CHECK(Launcher::Private::ReserveSourceResources({4ULL*1024*1024},limits));JET_CHECK(limits.maxCpuBytes==56ULL*1024*1024);
 auto prior=limits.maxCpuBytes;JET_CHECK(!Launcher::Private::ReserveSourceResources({5ULL*1024*1024},limits));JET_CHECK(limits.maxCpuBytes==prior);
 limits.maxCpuBytes=1;JET_CHECK(!Launcher::Private::ReserveSourceResources({4ULL*1024*1024},limits));JET_CHECK(limits.maxCpuBytes==1);
}
