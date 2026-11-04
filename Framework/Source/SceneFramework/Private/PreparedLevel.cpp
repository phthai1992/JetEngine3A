#include "PreparedLevel.h"
#include <cstring>
#include "ViewMatrices.h"
#include "EntityTransform.h"
namespace JetEngine::SceneFramework::Detail {
Core::RuntimeResult PreparedLevel::Decode(const Asset::CookedPayloadView& payload,const Asset::ProjectContentDesc& catalog,const WorldTypeRegistry& registry){
    LevelDocument validated;auto result=DecodeCookedLevel(payload,catalog,validated);if(!result)return result;
    const auto chunk=payload.chunks[0];void* copy=nullptr;result=storage_.Allocate(static_cast<std::size_t>(chunk.length),alignof(std::max_align_t),copy);if(!result)return result;std::memcpy(copy,payload.bytes.data+chunk.offset,static_cast<std::size_t>(chunk.length));WorldValue body;result=DecodeWorldValue({static_cast<const std::uint8_t*>(copy),static_cast<std::size_t>(chunk.length)},body);if(!result)return result;result=DecodeLevelDocument(body,level_);if(!result)return result;
    if(level_.objects.Size()){void* array=nullptr;result=storage_.Allocate(sizeof(Object)*level_.objects.Size(),alignof(Object),array);if(!result)return result;objects_=static_cast<Object*>(array);for(std::uint32_t i=0;i<level_.objects.Size();++i){new(objects_+i)Object{};auto& object=objects_[i];result=DecodeLevelObject(level_.objects.At(i),object.source);if(!result)return result;if(object.source.spawn.visual.mesh.IsValid()){bool mesh=false,material=false;for(const auto& file:catalog.Files()){if(file.payload.id==object.source.spawn.visual.mesh&&file.payload.kind==Asset::AssetKind::Mesh)mesh=true;if(file.payload.id==object.source.spawn.visual.material&&file.payload.kind==Asset::AssetKind::Material)material=true;}if(!mesh||!material)return DocumentError("Prepared visual mesh/material kind");}result=registry.Decode(object.source,level_,storage_,object.codec,object.config);if(!result)return DocumentError("Object "+Asset::ToString(object.source.localId)+" type "+std::string(object.source.type)+": "+result.Message(),result.Code());}}
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PreparedLevel::Populate(GameFramework::PlayLevel level,Asset::AssetId viewpoint,GameFramework::PlayObjectRef& selected){
    for(std::uint32_t i=0;i<level_.objects.Size();++i){auto& object=objects_[i];auto created=object.codec->construct(level,object.source.spawn,object.config);if(!created)return created.result;if(object.source.localId==viewpoint)selected=created.object;}return Core::RuntimeResult::Success();
}
Core::RuntimeResult PreparedLevel::ValidateAdmission(const GameFramework::PlayLimits& limits,std::size_t& aggregate)const{
    auto next=aggregate;for(std::uint32_t i=0;i<level_.objects.Size();++i){auto bytes=objects_[i].codec->type->size;if(bytes>limits.maxObjectBytes||bytes>limits.nativeObjectBytes||next>limits.nativeObjectBytes-bytes)return DocumentError("Initial aggregate native object reservation",Core::RuntimeResultCode::CapacityExceeded);next+=bytes;}aggregate=next;return Core::RuntimeResult::Success();
}
Core::RuntimeResult PreparedLevel::ValidateViewpoint(Asset::AssetId id)const{
    for(std::uint32_t i=0;i<level_.objects.Size();++i)if(objects_[i].source.localId==id){auto inverse=Math::Mat4::identity();return RenderCore::TryMakeViewFromWorld(World::ToWorldMatrix(objects_[i].source.spawn.transform),inverse);}return DocumentError("Viewpoint local UUID missing from required Level");
}
}
