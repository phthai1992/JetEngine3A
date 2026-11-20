#pragma once
#include "PlayObject.h"
#include "PlayTypeRegistry.h"
#include "IGameInstanceSource.h"
namespace JetEngine::ContentValidation {
class ValidationLifetimeComponent final:public GameFramework::PlayComponent {
    JET_OBJECT_BODY(ValidationLifetimeComponent,GameFramework::PlayComponent)
public:
    explicit ValidationLifetimeComponent(float seconds=1):duration_(seconds){}
    float Duration()const noexcept{return duration_;}
    float Elapsed()const noexcept{return elapsed_;}
protected:
    Core::RuntimeResult OnPrepare()override;
    Core::RuntimeResult OnUpdate(float)override;
private:float duration_,elapsed_=0;
};
class ValidationMarker final:public GameFramework::PlayObject {
    JET_OBJECT_BODY(ValidationMarker,GameFramework::PlayObject)
protected:Core::RuntimeResult OnCompose(GameFramework::ComponentBuilder&)override;
};
class ValidationProbe final:public GameFramework::PlayObject {
    JET_OBJECT_BODY(ValidationProbe,GameFramework::PlayObject)
protected:Core::RuntimeResult OnCompose(GameFramework::ComponentBuilder&)override;
};
Core::RuntimeResult RegisterValidationComponents(GameFramework::PlayTypeRegistry&);
Core::RuntimeResult CreateContentValidationModelPrototypeApplication(const EngineRuntime::SourceBootOptions&,
    Core::Owned<EngineRuntime::IGameInstanceSource>& out);
}
