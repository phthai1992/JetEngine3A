#include "TestFramework.h"

#include "EngineRuntime.h"
#include "NullRenderBackend.h"
#include "SandboxGameInstance.h"
#include "World.h"

#include <cstddef>
#include <cstdint>

namespace {

using namespace JetEngine;

EngineRuntime::GameInstancePtr NoopGameFactory() {
    return nullptr;
}

JET_TEST("SandboxGameInstance's World identity survives population and closing") {
    // EngineRuntime requires a graphics device to construct even though the
    // game contract no longer sees one; the shared engine test stand-in fills
    // the seat so the project's own sources stay free of graphics contracts
    // (SC-004). Never Initialize()'d.
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime engineForContext(graphics, &NoopGameFactory, 0);
    Sandbox::SandboxGameInstance sandbox;
    World::World world(World::WorldId{1}, 1);

    JET_CHECK(sandbox.OnInit(EngineRuntime::GameInstanceContext{9, engineForContext}));
    JET_CHECK(!sandbox.IsWorldPlaying());
    JET_CHECK(sandbox.CurrentWorldId().Value() == 0);

    const auto desc = sandbox.StartupWorld();
    JET_CHECK(desc.IsUsable());
    JET_CHECK(sandbox.OnWorldOpening(world, desc));
    const World::WorldId worldId = sandbox.CurrentWorldId();
    JET_CHECK(worldId.Value() != 0);
    JET_CHECK(sandbox.IsWorldPlaying());

    sandbox.OnWorldClosing(world, {});
    JET_CHECK(!sandbox.IsWorldPlaying());
    JET_CHECK(sandbox.CurrentWorldId().Value() == 0);

    sandbox.OnShutdown();
    JET_CHECK(!sandbox.IsWorldPlaying());
}

} // namespace
