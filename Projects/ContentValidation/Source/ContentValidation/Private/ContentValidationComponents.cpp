#include "ContentValidationComponents.h"
#include <cmath>
#include <algorithm>
namespace JetEngine::ContentValidation {
JET_OBJECT_IMPL_NO_FACTORY(ValidationLifetimeComponent,GameFramework::PlayComponent)
JET_OBJECT_IMPL(ValidationMarker,GameFramework::PlayObject)
JET_OBJECT_IMPL(ValidationProbe,GameFramework::PlayObject)
Core::RuntimeResult ValidationLifetimeComponent::OnPrepare(){
    return std::isfinite(duration_)&&duration_>0&&duration_<=60?Core::RuntimeResult::Success():Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,"Validation.Lifetime","Duration must be finite and in (0,60].");
}
Core::RuntimeResult ValidationLifetimeComponent::OnUpdate(float delta){
    elapsed_=std::min(duration_,elapsed_+delta);
    return elapsed_>=duration_?RequestRemove().result:Core::RuntimeResult::Success();
}
namespace {
Core::RuntimeResult ComposeLifetime(GameFramework::ComponentBuilder& b,float duration){
    GameFramework::ComponentSpawnDesc d;d.key="lifetime";d.updateEnabled=true;
    return b.AddComponent<ValidationLifetimeComponent>(d,duration).result;
}
}
Core::RuntimeResult ValidationMarker::OnCompose(GameFramework::ComponentBuilder& b){return ComposeLifetime(b,5);}
Core::RuntimeResult ValidationProbe::OnCompose(GameFramework::ComponentBuilder& b){return ComposeLifetime(b,10);}
Core::RuntimeResult RegisterValidationComponents(GameFramework::PlayTypeRegistry& types){
    auto r=types.RegisterComponent<ValidationLifetimeComponent>();if(r)r=types.Register<ValidationMarker>();if(r)r=types.Register<ValidationProbe>();return r;
}
}
