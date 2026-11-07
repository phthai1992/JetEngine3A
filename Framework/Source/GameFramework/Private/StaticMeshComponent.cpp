#include "StaticMeshComponent.h"
#include "PlayWorldState.h"
namespace JetEngine::GameFramework {
JET_OBJECT_IMPL_NO_FACTORY(StaticMeshComponent,SceneComponent)
namespace { Core::RuntimeResult Unbound(){return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,"Play.Mesh.Unbound");} }
Core::RuntimeResult StaticMeshComponent::GetVisual(PlayVisual& out)const{return world_?world_->ReadMesh(*this,out):Unbound();}
Core::RuntimeResult StaticMeshComponent::SetVisual(PlayVisual value){return world_?world_->SelectMesh(*this,value):Unbound();}
Core::RuntimeResult StaticMeshComponent::SetMesh(Asset::AssetId value){
    PlayVisual visual;auto result=GetVisual(visual);if(!result)return result;
    if(!value.IsValid()||!visual.material.IsValid())return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Mesh.Pair");
    visual.mesh=value;return SetVisual(visual);
}
Core::RuntimeResult StaticMeshComponent::SetMaterial(Asset::AssetId value){
    PlayVisual visual;auto result=GetVisual(visual);if(!result)return result;
    if(!value.IsValid()||!visual.mesh.IsValid())return Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,"Play.Mesh.Pair");
    visual.material=value;return SetVisual(visual);
}
Core::RuntimeResult StaticMeshComponent::ClearVisual(){return SetVisual({});}
Core::RuntimeResult StaticMeshComponent::SetVisible(bool value){return world_?world_->MeshVisibility(*this,value):Unbound();}
Core::RuntimeResult StaticMeshComponent::GetVisualStatus(PlayVisualStatus& out)const{return world_?world_->ReadMeshStatus(*this,out):Unbound();}
}
