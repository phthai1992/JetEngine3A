#pragma once

#include "FrameTime.h"
#include "InputSnapshot.h"
#include "World.h"

#include <cmath>

namespace JetEngine::ContentValidation::Prototypes {

// Independent project rules, intentionally without a common behavior base.
// Entity handles do not provide automatic preparation or close notification.
class InputMover final {
public:
    explicit InputMover(World::World& world) : entity_(world.CreateEntity()) {}
    World::EntityId Entity() const noexcept { return entity_; }
    bool Step(World::World& world, const Application::InputSnapshot& input,
              const Application::FrameTime& time) {
        if (!world.IsAlive(entity_)) return false;
        if (time.paused || time.deltaSeconds == 0) return true;
        if (!std::isfinite(time.deltaSeconds) || time.deltaSeconds < 0) return false;
        const auto step = static_cast<float>(4.0 * time.deltaSeconds);
        if (!std::isfinite(step) || step == 0) return false;
        const int direction = (input.IsDown(Application::InputButton::W) ? 1 : 0) -
                              (input.IsDown(Application::InputButton::S) ? 1 : 0);
        if (!direction) return true;
        Math::Transform placement = Math::Transform::identity();
        if (!world.GetLocalTransform(entity_, placement)) return false;
        placement.translation += Math::Vec3(0, 0, static_cast<float>(direction) * step);
        return world.SetLocalTransform(entity_, placement);
    }
    bool Remove(World::World& world) { return world.DestroyEntity(entity_); }
private:
    World::EntityId entity_{};
};

class TimeTarget final {
public:
    explicit TimeTarget(World::World& world) : entity_(world.CreateEntity()) {}
    World::EntityId Entity() const noexcept { return entity_; }
    double Elapsed() const noexcept { return elapsed_; }
    bool Step(World::World& world, const Application::FrameTime& time) {
        if (!world.IsAlive(entity_)) return false;
        if (time.paused || time.deltaSeconds == 0) return true;
        if (!std::isfinite(time.deltaSeconds) || time.deltaSeconds < 0) return false;
        const double next = elapsed_ + time.deltaSeconds;
        const float x = static_cast<float>(1.5 * next);
        if (!std::isfinite(x)) return false;
        Math::Transform placement = Math::Transform::identity();
        if (!world.GetLocalTransform(entity_, placement)) return false;
        placement.translation.setX(x);
        if (!world.SetLocalTransform(entity_, placement)) return false;
        elapsed_ = next;
        return true;
    }
    bool Remove(World::World& world) { return world.DestroyEntity(entity_); }
private:
    World::EntityId entity_{};
    double elapsed_ = 0;
};

} // namespace JetEngine::ContentValidation::Prototypes
