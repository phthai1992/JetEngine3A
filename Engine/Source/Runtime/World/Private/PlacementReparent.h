#pragma once
#include "EntityTransform.h"

namespace JetEngine::World::Detail {
// Pure binary64 placement checks; output is assigned only on success. No World
// storage, allocation, foundation helpers or gameplay identities are involved.
bool ValidReparentLocal(const Math::Transform&) noexcept;
bool KeepWorldLocal(const Math::Mat4& parentWorld, const Math::Mat4& childWorld,
                    Math::Transform& output) noexcept;
}
