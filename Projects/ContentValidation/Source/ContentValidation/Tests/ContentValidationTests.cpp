#include "TestFramework.h"
#include "CookedFixtureSource.h"
#include "EngineRuntime.h"
#include "NullGraphicsDevice.h"
#include "ContentValidationGameInstance.h"
#include "../Private/ContentValidationGameplayPrototypes.h"
#include <cmath>
namespace {
using namespace JetEngine;
JET_TEST("ContentValidation independently consumes its selected assets and reopens a real runtime World") {
    Tests::CookedFixtureSource bytes;Tests::FixtureProjectRecords content("ContentValidation");Tests::NullGraphicsDevice graphics;
    EngineRuntime::EngineRuntime runtime(graphics,&ContentValidation::CreateContentValidationGameInstance,501,EngineRuntime::RuntimeFailureInjection{},&bytes,&content.descriptor);
    JET_CHECK(runtime.Initialize({}));JET_CHECK(runtime.CurrentWorld()->AliveEntityCount()==133);
    World::WorldDesc replacement;replacement.name="IndependentContentReload";JET_CHECK(runtime.RequestOpenWorld(replacement));JET_CHECK(runtime.Tick(0.01,{}));
    JET_CHECK(runtime.CurrentWorld()->AliveEntityCount()==133);JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("ContentValidation mover and target use independent project input and time rules") {
    World::World world(World::WorldId{8201}, 1);
    ContentValidation::Prototypes::InputMover mover(world), idleMover(world);
    ContentValidation::Prototypes::TimeTarget target(world), idleTarget(world);
    Application::InputSnapshot held{};
    held.down = Application::ToInputButtonMask(Application::InputButton::W);
    Application::FrameTime time{}; time.deltaSeconds = 0.5;
    JET_CHECK(mover.Step(world, held, time)); JET_CHECK(target.Step(world, time));
    Math::Transform placement = Math::Transform::identity();
    JET_CHECK(world.GetLocalTransform(mover.Entity(), placement));
    JET_CHECK(std::fabs(static_cast<float>(placement.translation.getZ()) - 2.0f) < 0.0001f);
    JET_CHECK(world.GetLocalTransform(idleMover.Entity(), placement));
    JET_CHECK(static_cast<float>(placement.translation.getZ()) == 0);
    JET_CHECK(world.GetLocalTransform(target.Entity(), placement));
    JET_CHECK(std::fabs(static_cast<float>(placement.translation.getX()) - 0.75f) < 0.0001f);
    JET_CHECK(target.Elapsed() == 0.5); JET_CHECK(idleTarget.Elapsed() == 0);
    time.paused = true;
    JET_CHECK(mover.Step(world, held, time)); JET_CHECK(target.Step(world, time));
    JET_CHECK(target.Elapsed() == 0.5);
    time.paused = false; time.deltaSeconds = 0;
    JET_CHECK(mover.Step(world, held, time)); JET_CHECK(target.Step(world, time));
    JET_CHECK(world.GetLocalTransform(mover.Entity(), placement));
    JET_CHECK(static_cast<float>(placement.translation.getZ()) == 2);
}

JET_TEST("ContentValidation prototypes need explicit release and reject a replacement World") {
    Tests::CookedFixtureSource bytes; Tests::FixtureProjectRecords content("ContentValidation");
    Tests::NullGraphicsDevice graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &ContentValidation::CreateContentValidationGameInstance, 821,
        EngineRuntime::RuntimeFailureInjection{}, &bytes, &content.descriptor);
    JET_CHECK(runtime.Initialize({})); auto& world = *runtime.CurrentWorld();
    JET_CHECK(world.AliveEntityCount() == 133);
    ContentValidation::Prototypes::InputMover mover(world);
    ContentValidation::Prototypes::TimeTarget target(world);
    JET_CHECK(world.AliveEntityCount() == 135);
    JET_CHECK(mover.Remove(world)); JET_CHECK(target.Remove(world)); JET_CHECK(target.Remove(world));
    JET_CHECK(world.IsAlive(target.Entity())); JET_CHECK(world.PendingDestroyCount() == 2);
    JET_CHECK(runtime.Tick(0, {})); JET_CHECK(world.AliveEntityCount() == 133);
    JET_CHECK(!target.Remove(world));
    ContentValidation::Prototypes::InputMover outgoing(world);
    World::WorldDesc next; next.name = "PrototypeConsumerReload";
    JET_CHECK(runtime.RequestOpenWorld(next)); JET_CHECK(runtime.Tick(0, {}));
    Application::FrameTime time{}; time.deltaSeconds = 0.5;
    JET_CHECK(!outgoing.Step(*runtime.CurrentWorld(), {}, time));
    JET_CHECK(runtime.CurrentWorld()->AliveEntityCount() == 133);
    JET_CHECK(runtime.FinalizeShutdown());
}
}
