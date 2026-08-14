#pragma once

namespace JetEngine::World {

class World;

// Possession is a gameplay rule; the Engine World module must never take one
// as a parameter.
void PossessEntity(World& world, int playerControllerId);

} // namespace JetEngine::World
