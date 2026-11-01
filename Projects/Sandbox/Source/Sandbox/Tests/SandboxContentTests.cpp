#include "TestFramework.h"
#include "CookedFixtureSource.h"
#include "EngineRuntime.h"
#include "NullGraphicsDevice.h"
#include "SandboxGameInstance.h"
namespace {
using namespace JetEngine;
JET_TEST("Sandbox consumes selected cooked content through actual runtime World open close and reset") {
    Tests::CookedFixtureSource bytes;Tests::FixtureProjectRecords content("Sandbox");Tests::NullGraphicsDevice graphics;
    for(std::uint64_t session=401;session<403;++session){
        EngineRuntime::EngineRuntime runtime(graphics,&Sandbox::CreateSandboxGameInstance,session,EngineRuntime::RuntimeFailureInjection{},&bytes,&content.descriptor);
        JET_CHECK(runtime.Initialize({}));JET_CHECK(runtime.CurrentWorld()!=nullptr);
        auto replacement=World::WorldDesc{};replacement.name="ReloadContent";JET_CHECK(runtime.RequestOpenWorld(replacement));JET_CHECK(runtime.Tick(0.01,{}));
        JET_CHECK(runtime.FinalizeShutdown());JET_CHECK(runtime.CurrentWorld()==nullptr);
    }
}
}
