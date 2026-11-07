#include "PlayComponent.h"
namespace JetEngine::GameFramework {
JET_OBJECT_IMPL_NO_FACTORY(PlayComponent,ObjectRuntime::Object)
Core::RuntimeResult PlayComponent::OnPrepare(){return Core::RuntimeResult::Success();}
Core::RuntimeResult PlayComponent::OnStart(){return Core::RuntimeResult::Success();}
Core::RuntimeResult PlayComponent::OnUpdate(float){return Core::RuntimeResult::Success();}
Core::RuntimeResult PlayComponent::OnStop(PlayEndReason){return Core::RuntimeResult::Success();}
Core::RuntimeResult PlayComponent::OnRelease(){return Core::RuntimeResult::Success();}
// Component admission/dispatch is deliberately closed until T017 binds the
// exact qualified owner through initialized native admission.
bool PlayComponent::AcceptAdmission(ObjectRuntime::ObjectAdmissionMode,ObjectRuntime::ObjectId)const noexcept{return false;}
bool PlayComponent::AcceptDestroyRequest()noexcept{return nativeReleaseReady_;}
}
