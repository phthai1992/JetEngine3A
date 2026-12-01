#pragma once
#include "LevelId.h"
namespace JetEngine::World {
// Technical group flags only; content schemas and gameplay belong above World.
// New groups are candidates until the owner explicitly publishes them.
struct LevelDesc final {
    bool published = false, visible = true;
};
}
