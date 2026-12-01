#pragma once

#include "FrameTime.h"
#include "InputSnapshot.h"
#include "World.h"

#include <cmath>

namespace JetEngine::Sandbox::Prototypes {

// Concrete pre-Framework proof. The project manually supplies each World,
// schedules each step and removes each entity before that World disappears.
class InputMover final {
public:
    explicit InputMover(World::World& world) : entity_(world.CreateEntity()) {
    }
    World::EntityId Entity() const noexcept {
        return entity_;
    }
    bool Step(World::World& world, const Application::InputSnapshot& input,
              const Application::FrameTime& time) {
        if (!world.IsAlive(entity_))
            return false;
        if (time.paused || time.deltaSeconds == 0)
            return true;
        if (!std::isfinite(time.deltaSeconds) || time.deltaSeconds < 0)
            return false;
        const auto distance = static_cast<float>(3.0 * time.deltaSeconds);
        if (!std::isfinite(distance) || distance == 0)
            return false;
        Math::Transform local = Math::Transform::Identity();
        if (!world.GetLocalTransform(entity_, local))
            return false;
        const float direction = static_cast<float>(input.IsDown(Application::InputButton::D)) -
                                static_cast<float>(input.IsDown(Application::InputButton::A));
        if (direction == 0)
            return true;
        local.translation += Math::Vec3(direction * distance, 0, 0);
        return world.SetLocalTransform(entity_, local);
    }
    bool Remove(World::World& world) {
        return world.DestroyEntity(entity_);
    }

private:
    World::EntityId entity_{};
};

class TimeTarget final {
public:
    explicit TimeTarget(World::World& world) : entity_(world.CreateEntity()) {
    }
    World::EntityId Entity() const noexcept {
        return entity_;
    }
    double Elapsed() const noexcept {
        return elapsed_;
    }
    bool Step(World::World& world, const Application::FrameTime& time) {
        if (!world.IsAlive(entity_))
            return false;
        if (time.paused || time.deltaSeconds == 0)
            return true;
        if (!std::isfinite(time.deltaSeconds) || time.deltaSeconds < 0)
            return false;
        const double next = elapsed_ + time.deltaSeconds;
        const auto y = static_cast<float>(2.0 * next);
        if (!std::isfinite(y))
            return false;
        Math::Transform local = Math::Transform::Identity();
        if (!world.GetLocalTransform(entity_, local))
            return false;
        local.translation.y = y;
        if (!world.SetLocalTransform(entity_, local))
            return false;
        elapsed_ = next;
        return true;
    }
    bool Remove(World::World& world) {
        return world.DestroyEntity(entity_);
    }

private:
    World::EntityId entity_{};
    double elapsed_ = 0;
};

} // namespace JetEngine::Sandbox::Prototypes
