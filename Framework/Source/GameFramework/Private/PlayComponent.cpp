#include "PlayComponent.h"
#include "PlayWorldState.h"
namespace JetEngine::GameFramework {
JET_OBJECT_IMPL_NO_FACTORY(PlayComponent,ObjectRuntime::Object)
Core::RuntimeResult PlayComponent::OnPrepare(){return Core::RuntimeResult::Success();}
Core::RuntimeResult PlayComponent::OnStart(){return Core::RuntimeResult::Success();}
Core::RuntimeResult PlayComponent::OnUpdate(float){return Core::RuntimeResult::Success();}
Core::RuntimeResult PlayComponent::OnStop(PlayEndReason){return Core::RuntimeResult::Success();}
Core::RuntimeResult PlayComponent::OnRelease(){return Core::RuntimeResult::Success();}
// Only initialized native admission can bind the exact qualified owner.
bool PlayComponent::AcceptAdmission(ObjectRuntime::ObjectAdmissionMode mode,ObjectRuntime::ObjectId id)const noexcept{
    return mode==ObjectRuntime::ObjectAdmissionMode::Owned&&world_&&world_->ComponentAdmissionAllowed(*this,id);
}
bool PlayComponent::AcceptDestroyRequest()noexcept{return nativeReleaseReady_;}
Core::RuntimeResult PlayComponent::SetUpdateEnabled(bool enabled){
    using C=Core::RuntimeResultCode;
    if(!world_)return Detail::PlayAccessArena::Result(C::InvalidTransition);
    if(!world_->OnOwnerThread())return Detail::PlayAccessArena::Result(C::ThreadViolation);
    return world_->SetComponentUpdate(*this,enabled);
}
// The runtime-mutation story supplies removal semantics. Until then this seat
// rejects explicitly and never pretends that the native member was removed.
PlayRequestResult PlayComponent::RequestRemove(ComponentRemovalPolicy){
    return {Detail::PlayAccessArena::Result(world_&&!world_->OnOwnerThread()?Core::RuntimeResultCode::ThreadViolation:Core::RuntimeResultCode::Unsupported,"Play.Component.RemovePending")};
}

}
