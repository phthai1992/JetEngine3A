#pragma once

#include "World.h"

namespace JetEngine::Application {
struct FrameTime;
} // namespace JetEngine::Application

namespace JetEngine::World {

// Test-only access point to World's engine-only lifecycle operations. See the
// friend declaration and comment on World in World/Public/World.h. Production
// code reaches these through EngineRuntime's WorldContext, never here.
struct WorldTestAccess final {
    static EntityId SaturateGeneration(World& world, EntityId id) {
        auto* slot = world.FindAliveSlot(id);
        if (!slot) return {};
        slot->generation = UINT32_MAX;
        return {id.world,id.index,UINT32_MAX};
    }
    static Core::RuntimeResult BeginPlay(World& world) { return world.BeginPlay(); }
    static void Tick(World& world, const Application::FrameTime& time) { world.Tick(time); }
    static void FlushPendingRelease(World& world) { world.FlushPendingRelease(); }
    static void EndPlay(World& world) noexcept { world.EndPlay(); }
};

} // namespace JetEngine::World
