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
    static Core::RuntimeResult CreateLevel(World& w, LevelDesc d, LevelId& out) {
        return w.CreateLevel(d, out);
    }
    static Core::RuntimeResult PublishLevel(World& w, LevelId id) {
        return w.PublishLevel(id);
    }
    static Core::RuntimeResult CloseLevel(World& w, LevelId id) {
        return w.BeginLevelClose(id);
    }
    static Core::RuntimeResult ReleaseLevel(World& w, LevelId id) {
        return w.ReleaseLevel(id);
    }
    static void CommitLevelVisibility(World& w) noexcept {
        w.CommitLevelVisibility();
    }
    static LevelId SaturateLevel(World& w, LevelId id) {
        w.levels_[id.index].generation = UINT32_MAX;
        id.generation = UINT32_MAX;
        return id;
    }

    static EntityId SaturateGeneration(World& world, EntityId id) {
        auto* slot = world.FindAliveSlot(id);
        if (!slot)
            return {};
        slot->generation = UINT32_MAX;
        return {id.world, id.index, UINT32_MAX};
    }
    static Core::RuntimeResult BeginPlay(World& world) {
        return world.BeginPlay();
    }
    static void Tick(World& world, const Application::FrameTime& time) {
        world.Tick(time);
    }
    static void FlushPendingRelease(World& world) {
        world.FlushPendingRelease();
    }
    static void EndPlay(World& world) noexcept {
        world.EndPlay();
    }
};

} // namespace JetEngine::World
