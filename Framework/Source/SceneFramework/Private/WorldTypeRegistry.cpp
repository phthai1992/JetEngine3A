#include "WorldTypeRegistry.h"
#include "DocumentValidation.h"
#include <cstring>
namespace JetEngine::SceneFramework {
JET_OBJECT_IMPL(SceneObject,GameFramework::PlayObject)
namespace {
Core::RuntimeResult Empty(WorldValue v,PlanDecodeContext&,const void*& out){if(v.Kind()!=WorldValueKind::Table||v.Size())return DocumentError("jet.scene.object data must be empty");out=nullptr;return Core::RuntimeResult::Success();}
Core::RuntimeResult NoDependencies(WorldValue,const void*,CodecDependencies& out){out={};return Core::RuntimeResult::Success();}
GameFramework::PlayCreateResult Construct(GameFramework::PlayLevel level,const GameFramework::PlaySpawnDesc& spawn,const void*){return level.Create<SceneObject>(spawn);}
}
Core::RuntimeResult WorldTypeRegistry::RegisterSceneObject(){return Register({"jet.scene.object",1,&SceneObject::StaticClass(),Empty,NoDependencies,Construct});}
Core::RuntimeResult WorldTypeRegistry::Register(WorldTypeCodec descriptor){
    if(!descriptor.key||!Detail::Key(descriptor.key,true)||!descriptor.version||!descriptor.type||!ObjectRuntime::ClassDescendsFrom(descriptor.type,GameFramework::PlayObject::StaticClass())||!descriptor.decode||!descriptor.dependencies||!descriptor.construct)return DocumentError("Invalid codec descriptor",Core::RuntimeResultCode::InvalidArgument);
    if(auto* prior=Find(descriptor.key,descriptor.version)){if(prior->type==descriptor.type&&prior->decode==descriptor.decode&&prior->dependencies==descriptor.dependencies&&prior->construct==descriptor.construct)return Core::RuntimeResult::Success();return DocumentError("Conflicting codec key/version",Core::RuntimeResultCode::InvalidArgument);}
    if(count_==128)return DocumentError("Codec registry capacity",Core::RuntimeResultCode::CapacityExceeded);auto& entry=entries_[count_++];std::strcpy(entry.key.data(),descriptor.key);entry.codec=descriptor;entry.codec.key=entry.key.data();return Core::RuntimeResult::Success();
}
const WorldTypeCodec* WorldTypeRegistry::Find(std::string_view key,std::uint32_t version)const noexcept{for(std::uint32_t i=0;i<count_;++i)if(key==entries_[i].key.data()&&version==entries_[i].codec.version)return &entries_[i].codec;return nullptr;}
Core::RuntimeResult WorldTypeRegistry::Decode(const LevelObject& object,const LevelDocument& level,PlanDecodeContext& context,const WorldTypeCodec*& codec,const void*& output)const{
    auto* found=Find(object.type,object.dataVersion);if(!found){bool known=false;for(std::uint32_t i=0;i<count_;++i)if(object.type==entries_[i].key.data())known=true;return DocumentError("Unknown codec type/dataVersion "+std::to_string(object.dataVersion),known?Core::RuntimeResultCode::Unsupported:Core::RuntimeResultCode::DataInvalid);}const void* config=nullptr;CodecDependencies deps;
    try{auto result=found->decode(object.data,context,config);if(!result)return result;result=found->dependencies(object.data,config,deps);if(!result)return result;
        if(deps.count>64)return DocumentError("Codec dependency cap",Core::RuntimeResultCode::CapacityExceeded);
        for(std::uint32_t i=0;i<deps.count;++i){bool declared=false;for(std::uint32_t j=0;j<level.dependencyCount;++j)if(deps.ids[i]==level.dependencies[j])declared=true;if(!declared||!deps.ids[i].IsValid())return DocumentError("Codec dependency not declared by Level");}
    }catch(...){return DocumentError("Codec decode/dependencies threw");}codec=found;output=config;return Core::RuntimeResult::Success();
}
}
