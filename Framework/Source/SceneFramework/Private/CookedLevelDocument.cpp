#include "DocumentValidation.h"
#include "EntityTransform.h"
#include <cmath>
namespace JetEngine::SceneFramework {
Core::RuntimeResult DecodeLevelObject(WorldValue v,LevelObject& out){
    using namespace Detail;LevelObject next;std::int64_t version=0;
    if(!Fields(v,{"id","type","dataVersion","name","transform","updateEnabled","visible","data"},{"visual"})||!Id(v.Get("id"),next.localId)||!Text(v.Get("type"),next.type,96)||!Key(next.type,true)||!v.Get("dataVersion").Integer(version)||version<=0||version>UINT32_MAX||!Text(v.Get("name"),next.name,128)||!v.Get("updateEnabled").Boolean(next.spawn.updateEnabled)||!v.Get("visible").Boolean(next.spawn.visible))return DocumentError("Level object id/type/dataVersion/name/flags");
    next.dataVersion=static_cast<std::uint32_t>(version);next.data=v.Get("data");if(next.data.Kind()!=WorldValueKind::Table||next.data.Bytes().size>16*1024||!CustomDepth(next.data))return DocumentError("Level object data table/size/depth");
    auto t=v.Get("transform");if(!Fields(t,{"translation","rotation","scale"}))return DocumentError("Level object transform fields");
    float values[10];unsigned at=0;for(auto key:{"translation","rotation","scale"}){auto array=t.Get(key);const auto count=std::string_view(key)=="rotation"?4u:3u;if(array.Kind()!=WorldValueKind::Array||array.Size()!=count)return DocumentError("Level object transform array");for(unsigned i=0;i<count;++i)if(!Float(array.At(i),values[at++]))return DocumentError("Level object transform finite float32");}
    double norm=0;for(unsigned i=3;i<7;++i)norm+=double(values[i])*values[i];if(std::abs(norm-1)>0.0001)return DocumentError("Level object rotation unit quaternion");
    next.spawn.transform.translation=Math::Vec3(values[0],values[1],values[2]);next.spawn.transform.rotation=Math::Quaternion(values[3],values[4],values[5],values[6]);next.spawn.transform.scale=Math::Vec3(values[7],values[8],values[9]);
    auto matrix=World::ToWorldMatrix(next.spawn.transform);for(int c=0;c<4;++c)for(int r=0;r<4;++r)if(!std::isfinite(static_cast<float>(matrix.getElem(c,r))))return DocumentError("Level object derived transform finite");
    if(auto visual=v.Get("visual"))if(!Fields(visual,{"mesh","material"})||!Id(visual.Get("mesh"),next.spawn.visual.mesh)||!Id(visual.Get("material"),next.spawn.visual.material))return DocumentError("Level object visual mesh/material");
    out=next;return Core::RuntimeResult::Success();
}
Core::RuntimeResult DecodeLevelDocument(WorldValue value,LevelDocument& out){
    using namespace Detail;std::int64_t schema=0;if(value.Get("version").Integer(schema)&&schema!=1)return DocumentError("Level unsupported schema version "+std::to_string(schema),Core::RuntimeResultCode::Unsupported);LevelDocument next;std::string_view format,name;
    if(!Fields(value,{"format","version","name","dependencies","objects"})||!value.Get("format").String(format)||format!="jetlevel"||!Version(value.Get("version"))||!Text(value.Get("name"),name,128)||value.Get("dependencies").Kind()!=WorldValueKind::Array||value.Get("objects").Kind()!=WorldValueKind::Array)return DocumentError("Level root format/version/name/dependencies/objects");
    next.nameBytes=static_cast<std::uint32_t>(name.size());std::memcpy(next.name.data(),name.data(),name.size());auto deps=value.Get("dependencies");if(deps.Size()>64)return DocumentError("Level dependency cap",Core::RuntimeResultCode::CapacityExceeded);
    for(std::uint32_t i=0;i<deps.Size();++i){Asset::AssetId id;if(!Id(deps.At(i),id))return DocumentError("Level dependency UUID");auto before=next.dependencyCount;if(!AddDependency(next,id)||before==next.dependencyCount)return DocumentError("Level duplicate dependency");}
    next.objects=value.Get("objects");if(next.objects.Size()>2048)return DocumentError("Level aggregate object cap",Core::RuntimeResultCode::CapacityExceeded);
    std::array<Asset::AssetId,2048> ids{};std::size_t encoded=0;
    for(std::uint32_t i=0;i<next.objects.Size();++i){LevelObject object;auto result=DecodeLevelObject(next.objects.At(i),object);if(!result)return result;
        for(std::uint32_t j=0;j<i;++j)if(ids[j]==object.localId)return DocumentError("Level duplicate local object UUID");ids[i]=object.localId;encoded+=object.data.Bytes().size;if(encoded>512*1024)return DocumentError("Level aggregate data cap",Core::RuntimeResultCode::CapacityExceeded);
        if(object.spawn.visual.mesh.IsValid()&&(!AddDependency(next,object.spawn.visual.mesh)||!AddDependency(next,object.spawn.visual.material)))return DocumentError("Level inferred dependency cap",Core::RuntimeResultCode::CapacityExceeded);
    }
    std::sort(next.dependencies.begin(),next.dependencies.begin()+next.dependencyCount,[](auto a,auto b){return a.bytes<b.bytes;});out=next;return Core::RuntimeResult::Success();
}
Core::RuntimeResult Detail::ExactDependencies(const Asset::CookedPayloadView& payload,const Asset::ProjectContentDesc& catalog,const Asset::AssetId* ids,std::size_t count,Asset::AssetKind kind){
    if(!catalog.ValidCatalog())return DocumentError("Invalid counted catalog");auto chunk=payload.chunks[1];if(chunk.count!=count)return DocumentError("DEPS exact direct set size");
    std::array<Asset::AssetId,64> sorted{};std::copy_n(ids,count,sorted.begin());std::sort(sorted.begin(),sorted.begin()+count,[](auto a,auto b){return a.bytes<b.bytes;});
    for(std::size_t i=0;i<count;++i){auto ptr=payload.bytes.data+chunk.offset+i*48;Asset::AssetId id;Asset::ContentKey key;std::copy_n(ptr,16,id.bytes.begin());std::copy_n(ptr+16,32,key.bytes.begin());if(id!=sorted[i])return DocumentError("DEPS exact direct AssetId");bool found=false;
        for(const auto& file:catalog.Files())if(file.payload.id==id){if(file.payload.key!=key||(kind==Asset::AssetKind::LevelDocument?file.payload.kind!=kind:static_cast<unsigned>(file.payload.kind)>3))return DocumentError("DEPS catalog kind/key");found=true;break;}if(!found)return DocumentError("DEPS missing catalog AssetId");}
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult DecodeCookedLevel(const Asset::CookedPayloadView& candidate,const Asset::ProjectContentDesc& catalog,LevelDocument& out){
    Asset::CookedPayloadView payload;auto verified=Detail::CheckedPayload(candidate,Asset::AssetKind::LevelDocument,payload);if(!verified)return verified;
    if(payload.descriptor.kind!=Asset::AssetKind::LevelDocument||payload.chunkCount!=2)return DocumentError("Level envelope kind/chunks");auto c=payload.chunks[0];WorldValue value;auto result=DecodeWorldValue({payload.bytes.data+c.offset,static_cast<std::size_t>(c.length)},value);if(!result)return result;LevelDocument next;result=DecodeLevelDocument(value,next);if(!result)return result;result=Detail::ExactDependencies(payload,catalog,next.dependencies.data(),next.dependencyCount,Asset::AssetKind::Mesh);if(result)out=next;return result;
}
}
