#include "TestFramework.h"
#include "CookedFixtureSource.h"
#include "EngineRuntime.h"
#include "NullGraphicsDevice.h"
#include "ContentValidationGameInstance.h"
namespace {
using namespace JetEngine;
JET_TEST("ContentValidation independently consumes its selected assets and reopens a real runtime World") {
    Tests::CookedFixtureSource bytes;Tests::FixtureProjectRecords content("ContentValidation");Tests::NullGraphicsDevice graphics;
    EngineRuntime::EngineRuntime runtime(graphics,&ContentValidation::CreateContentValidationGameInstance,501,EngineRuntime::RuntimeFailureInjection{},&bytes,&content.descriptor);
    JET_CHECK(runtime.Initialize({}));JET_CHECK(runtime.CurrentWorld()->AliveEntityCount()==133);
    World::WorldDesc replacement;replacement.name="IndependentContentReload";JET_CHECK(runtime.RequestOpenWorld(replacement));JET_CHECK(runtime.Tick(0.01,{}));
    JET_CHECK(runtime.CurrentWorld()->AliveEntityCount()==133);JET_CHECK(runtime.FinalizeShutdown());
}
}
