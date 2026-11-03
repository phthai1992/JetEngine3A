#pragma once
#include "PlayGame.h"
namespace JetEngine::ContentValidation {
// An ordinary C++ manager uses the World surface without inheriting PlayObject.
class ContentValidationPlayManager final {
public:
    Core::RuntimeResult Reset(GameFramework::PlayWorld,GameFramework::PlayGame&,GameFramework::PlayObjectRef prior);
    Core::RuntimeResult Step(GameFramework::PlayGame&);
private:
    GameFramework::PlayWorld world_;
    GameFramework::PlayObjectRef probe_{};
    unsigned phase_=0;
};
class ContentValidationPlayGame final : public GameFramework::PlayGame {
protected:
    Core::RuntimeResult OnConfigure(GameFramework::PlayTypeRegistry&) override;
    GameFramework::PlayLevelDesc StartupLevel() const override;
    Core::RuntimeResult OnLevelSetup(GameFramework::PlayWorld) override;
    Core::RuntimeResult OnFrame(float) override;
    Core::RuntimeResult OnLevelClosing(GameFramework::PlayEndReason) override;
private:
    ContentValidationPlayManager manager_;
    GameFramework::PlayObjectRef mover_{},target_{};
    std::uint64_t frames_=0,reportedEffects_=0;
};
Core::Owned<GameFramework::PlayGame> CreateContentValidationPlayGame();
}
