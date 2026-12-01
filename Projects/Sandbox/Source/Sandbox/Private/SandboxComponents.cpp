#include "SandboxComponents.h"
#include <algorithm>
namespace JetEngine::Sandbox {
JET_OBJECT_IMPL_NO_FACTORY(SandboxHealthComponent, GameFramework::PlayComponent)
JET_OBJECT_IMPL(SandboxPlayer, GameFramework::PlayObject)
JET_OBJECT_IMPL(SandboxDestructible, GameFramework::PlayObject)
Core::RuntimeResult SandboxHealthComponent::OnPrepare() {
    return maximum_ >= 1 && maximum_ <= 10000
               ? Core::RuntimeResult::Success()
               : Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                              "Sandbox.Health", "Maximum health must be 1..10000.");
}
void SandboxHealthComponent::ApplyDamage(int amount) noexcept {
    // Bound the subtrahend first, including INT_MAX/negative input.
    current_ = std::max(0, current_ - std::clamp(amount, 0, std::max(0, maximum_)));
}
namespace {
Core::RuntimeResult ComposeHealth(GameFramework::ComponentBuilder& b, int maximum) {
    GameFramework::ComponentSpawnDesc d;
    d.key = "health";
    return b.AddComponent<SandboxHealthComponent>(d, maximum).result;
}
}
Core::RuntimeResult SandboxPlayer::OnCompose(GameFramework::ComponentBuilder& b) {
    return ComposeHealth(b, 100);
}
Core::RuntimeResult SandboxDestructible::OnCompose(GameFramework::ComponentBuilder& b) {
    return ComposeHealth(b, 250);
}
Core::RuntimeResult RegisterSandboxComponents(GameFramework::PlayTypeRegistry& types) {
    auto r = types.RegisterComponent<SandboxHealthComponent>();
    if (r)
        r = types.Register<SandboxPlayer>();
    if (r)
        r = types.Register<SandboxDestructible>();
    return r;
}
}
