#pragma once
#include "PlayObject.h"
#include "PlayTypeRegistry.h"
#include "IGameInstanceSource.h"
namespace JetEngine::Sandbox {
class SandboxHealthComponent final : public GameFramework::PlayComponent {
    JET_OBJECT_BODY(SandboxHealthComponent, GameFramework::PlayComponent)
public:
    explicit SandboxHealthComponent(int maximum = 100) : maximum_(maximum), current_(maximum) {
    }
    int Maximum() const noexcept {
        return maximum_;
    }
    int Current() const noexcept {
        return current_;
    }
    void ApplyDamage(int amount) noexcept;

protected:
    Core::RuntimeResult OnPrepare() override;

private:
    int maximum_, current_;
};
class SandboxPlayer final : public GameFramework::PlayObject {
    JET_OBJECT_BODY(SandboxPlayer, GameFramework::PlayObject)
protected:
    Core::RuntimeResult OnCompose(GameFramework::ComponentBuilder&) override;
};
class SandboxDestructible final : public GameFramework::PlayObject {
    JET_OBJECT_BODY(SandboxDestructible, GameFramework::PlayObject)
protected:
    Core::RuntimeResult OnCompose(GameFramework::ComponentBuilder&) override;
};
Core::RuntimeResult RegisterSandboxComponents(GameFramework::PlayTypeRegistry&);
Core::RuntimeResult
CreateSandboxModelPrototypeApplication(const EngineRuntime::SourceBootOptions&,
                                       Core::Owned<EngineRuntime::IGameInstanceSource>& out);
}
