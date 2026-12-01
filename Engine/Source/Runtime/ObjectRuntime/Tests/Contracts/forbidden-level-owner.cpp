#include "World.h"
void UnsupportedClient(JetEngine::World::World& world) {
    JetEngine::World::LevelId id;
    world.CreateLevel({}, id);
    world.BeginLevelClose(id);
    world.ReleaseLevel(id);
}
