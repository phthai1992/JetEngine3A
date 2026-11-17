#include "DocumentValidation.h"
#include "EntityTransform.h"
#include "ViewMatrices.h"
#include <cmath>
namespace JetEngine::SceneFramework {
namespace {
Core::RuntimeResult Placement(WorldValue t,Math::Transform& out){
    using namespace Detail;
    if(!Fields(t,{"translation","rotation","scale"}))return DocumentError("Transform fields");
    float values[10]{};unsigned at=0;for(auto key:{"translation","rotation","scale"}){auto array=t.Get(key);const auto count=std::string_view(key)=="rotation"?4u:3u;if(array.Kind()!=WorldValueKind::Array||array.Size()!=count)return DocumentError("Transform array");for(unsigned i=0;i<count;++i)if(!Float(array.At(i),values[at++]))return DocumentError("Transform finite float32");}
    double norm=0;for(unsigned i=3;i<7;++i)norm+=double(values[i])*values[i];if(std::abs(norm-1)>0.0001)return DocumentError("Transform unit quaternion");
    auto next=Math::Transform::identity();next.translation=Math::Vec3(values[0],values[1],values[2]);next.rotation=Math::Quaternion(values[3],values[4],values[5],values[6]);next.scale=Math::Vec3(values[7],values[8],values[9]);
    const auto matrix=World::ToWorldMatrix(next);for(int c=0;c<4;++c)for(int r=0;r<4;++r)if(!std::isfinite(static_cast<float>(matrix.getElem(c,r))))return DocumentError("Derived transform finite");out=next;return Core::RuntimeResult::Success();
}
}
Core::RuntimeResult DecodeLevelComponent(WorldValue v,LevelComponent& out){
    using namespace Detail;LevelComponent next;std::int64_t version=0;
    if(!Fields(v,{"key","type","dataVersion","data"},{"updateEnabled","scene"})||!Text(v.Get("key"),next.key,64)||!Key(next.key)||!Text(v.Get("type"),next.type,96)||!Key(next.type,true)||!v.Get("dataVersion").Integer(version)||version<=0||version>UINT32_MAX)return DocumentError("Component key/type/dataVersion");
    next.dataVersion=static_cast<std::uint32_t>(version);next.data=v.Get("data");if(next.data.Kind()!=WorldValueKind::Table||next.data.Bytes().size>16*1024||!CustomDepth(next.data))return DocumentError("Component data table/size/depth");
    if(auto flag=v.Get("updateEnabled"))if(!flag.Boolean(next.updateEnabled))return DocumentError("Component updateEnabled");
    if(auto scene=v.Get("scene")){next.hasScene=true;if(!Fields(scene,{},{"parent","transform"}))return DocumentError("Component scene fields");if(auto parent=scene.Get("parent"))if(!Text(parent,next.parent,64)||(next.parent!="@root"&&!Key(next.parent)))return DocumentError("Component parent key");if(auto t=scene.Get("transform")){auto r=Placement(t,next.local);if(!r)return r;}}
    out=next;return Core::RuntimeResult::Success();
}
Core::RuntimeResult DecodeLevelObject(WorldValue v,LevelObject& out,std::uint32_t semanticVersion){
    if(semanticVersion<1||semanticVersion>4)return DocumentError("Unsupported object schema",Core::RuntimeResultCode::Unsupported);
    using namespace Detail;LevelObject next;std::int64_t version=0;
    const auto opt=semanticVersion==4?std::initializer_list<std::string_view>{"components","model","nodeOverrides"}:(semanticVersion==3?std::initializer_list<std::string_view>{"components"}:std::initializer_list<std::string_view>{"visual"});
    if(!Fields(v,{"id","type","dataVersion","name","transform","updateEnabled","visible","data"},opt)||!Id(v.Get("id"),next.localId)||!Text(v.Get("type"),next.type,96)||!Key(next.type,true)||!v.Get("dataVersion").Integer(version)||version<=0||version>UINT32_MAX||!Text(v.Get("name"),next.name,128)||!v.Get("updateEnabled").Boolean(next.spawn.updateEnabled)||!v.Get("visible").Boolean(next.spawn.visible))return DocumentError("Level object id/type/dataVersion/name/flags");
    if(semanticVersion==4&&(v.Get("model")||v.Get("nodeOverrides")))return DocumentError("Level object model declarations unsupported until US4",Core::RuntimeResultCode::Unsupported);
    next.dataVersion=static_cast<std::uint32_t>(version);next.data=v.Get("data");if(next.data.Kind()!=WorldValueKind::Table||next.data.Bytes().size>16*1024||!CustomDepth(next.data))return DocumentError("Level object data table/size/depth");
    auto placement=Placement(v.Get("transform"),next.spawn.transform);if(!placement)return placement;
    next.components=v.Get("components");if(next.components){if(next.components.Kind()!=WorldValueKind::Array||next.components.Size()>63)return DocumentError("Owner component array/cap",Core::RuntimeResultCode::CapacityExceeded);
        std::array<LevelComponent,63> components{};const auto n=next.components.Size();for(unsigned i=0;i<n;++i){auto r=DecodeLevelComponent(next.components.At(i),components[i]);if(!r)return r;for(unsigned j=0;j<i;++j)if(components[i].key==components[j].key)return DocumentError("Duplicate component key");}
        for(unsigned i=0;i<n;++i){auto parent=components[i].parent;unsigned depth=0;while(parent!="@root"){unsigned j=0;for(;j<n&&components[j].key!=parent;++j){}if(j==n||++depth>n)return DocumentError("Dangling/cyclic component parent");parent=components[j].parent;}}
    }
    if(auto visual=v.Get("visual"))if(!Fields(visual,{"mesh","material"})||!Id(visual.Get("mesh"),next.spawn.visual.mesh)||!Id(visual.Get("material"),next.spawn.visual.material))return DocumentError("Level object visual mesh/material");
    out=next;return Core::RuntimeResult::Success();
}
Core::RuntimeResult DecodeLevelDocument(WorldValue value,LevelDocument& out){
    using namespace Detail;std::int64_t schema=0;if(value.Get("version").Integer(schema)&&(schema<1||schema>4))return DocumentError("Level unsupported schema version "+std::to_string(schema),Core::RuntimeResultCode::Unsupported);LevelDocument next;std::string_view format,name;
    const auto opt=schema==4?std::initializer_list<std::string_view>{"initialStreamingLevels","viewpoint","preparedModels","runtimeMaterials","models"}:std::initializer_list<std::string_view>{"initialStreamingLevels","viewpoint"};
    const bool fields=schema>=2?Fields(value,{"format","version","name","dependencies","objects"},opt):Fields(value,{"format","version","name","dependencies","objects"});
    if(!fields||!value.Get("format").String(format)||format!="jetlevel"||(schema<1||schema>4)||!Text(value.Get("name"),name,128)||value.Get("dependencies").Kind()!=WorldValueKind::Array||value.Get("objects").Kind()!=WorldValueKind::Array)return DocumentError("Level root format/version/name/dependencies/objects");
    if(schema==4&&(value.Get("preparedModels")||value.Get("runtimeMaterials")||value.Get("models")))return DocumentError("Level model declarations unsupported until US4",Core::RuntimeResultCode::Unsupported);
    next.semanticVersion=static_cast<std::uint32_t>(schema);
    if(auto initial=value.Get("initialStreamingLevels")){if(initial.Kind()!=WorldValueKind::Array)return DocumentError("Level initialStreamingLevels array");if(initial.Size()>3)return DocumentError("Level <=3 initial streams",Core::RuntimeResultCode::CapacityExceeded);for(std::uint32_t i=0;i<initial.Size();++i){auto& id=next.initialStreamingLevels[i];if(!Id(initial.At(i),id))return DocumentError("Level initial stream UUID");for(std::uint32_t j=0;j<i;++j)if(id==next.initialStreamingLevels[j])return DocumentError("Level duplicate initial stream");++next.initialStreamingCount;}}
    next.nameBytes=static_cast<std::uint32_t>(name.size());std::memcpy(next.name.data(),name.data(),name.size());auto deps=value.Get("dependencies");if(deps.Size()>64)return DocumentError("Level dependency cap",Core::RuntimeResultCode::CapacityExceeded);
    for(std::uint32_t i=0;i<deps.Size();++i){Asset::AssetId id;if(!Id(deps.At(i),id))return DocumentError("Level dependency UUID");auto before=next.dependencyCount;if(!AddDependency(next,id)||before==next.dependencyCount)return DocumentError("Level duplicate dependency");}
    next.objects=value.Get("objects");if(next.objects.Size()>2048)return DocumentError("Level aggregate object cap",Core::RuntimeResultCode::CapacityExceeded);
    std::array<Asset::AssetId,2048> ids{};std::size_t encoded=0;std::uint32_t componentCount=next.objects.Size();
    for(std::uint32_t i=0;i<next.objects.Size();++i){LevelObject object;auto result=DecodeLevelObject(next.objects.At(i),object,next.semanticVersion);if(!result)return result;
        for(std::uint32_t j=0;j<i;++j)if(ids[j]==object.localId)return DocumentError("Level duplicate local object UUID");ids[i]=object.localId;encoded+=object.data.Bytes().size;if(encoded>512*1024)return DocumentError("Level aggregate data cap",Core::RuntimeResultCode::CapacityExceeded);
        if(object.spawn.visual.mesh.IsValid()&&(!AddDependency(next,object.spawn.visual.mesh)||!AddDependency(next,object.spawn.visual.material)))return DocumentError("Level inferred dependency cap",Core::RuntimeResultCode::CapacityExceeded);
        componentCount+=object.components.Size();if(componentCount>8192)return DocumentError("Level component cap",Core::RuntimeResultCode::CapacityExceeded);
        for(unsigned j=0;j<object.components.Size();++j){LevelComponent c;result=DecodeLevelComponent(object.components.At(j),c);if(!result)return result;encoded+=c.data.Bytes().size;if(encoded>512*1024)return DocumentError("Level aggregate data cap",Core::RuntimeResultCode::CapacityExceeded);}
    }
    if(auto viewpoint=value.Get("viewpoint")){auto& vp=next.viewpoint;
        if(schema>=3){
            if(!Fields(viewpoint,{"object","component"})||!Id(viewpoint.Get("object"),vp.object)||!Text(viewpoint.Get("component"),vp.component,64)||!Key(vp.component))return DocumentError("Level component viewpoint fields");
            bool found=false;for(unsigned i=0;i<next.objects.Size();++i){LevelObject object;auto r=DecodeLevelObject(next.objects.At(i),object,static_cast<std::uint32_t>(schema));if(!r)return r;if(object.localId==vp.object)for(unsigned j=0;j<object.components.Size();++j){LevelComponent c;r=DecodeLevelComponent(object.components.At(j),c);if(!r)return r;if(c.key==vp.component)found=true;}}
            if(!found)return DocumentError("Level viewpoint must name declared component");vp.present=true;
        }else{
        if(!Fields(viewpoint,{"object","verticalFovRadians","nearPlane","farPlane"})||!Id(viewpoint.Get("object"),vp.object)||!Float(viewpoint.Get("verticalFovRadians"),vp.verticalFovRadians)||!Float(viewpoint.Get("nearPlane"),vp.nearPlane)||!Float(viewpoint.Get("farPlane"),vp.farPlane))return DocumentError("Level local viewpoint fields");
        auto projection=Math::Mat4::identity();if(!RenderCore::TryMakePerspective(vp.verticalFovRadians,1,vp.nearPlane,vp.farPlane,projection))return DocumentError("Level viewpoint projection");
        bool found=false;for(std::uint32_t i=0;i<next.objects.Size();++i){LevelObject object;auto r=DecodeLevelObject(next.objects.At(i),object);if(!r)return r;if(object.localId==vp.object){auto inverse=Math::Mat4::identity();if(!RenderCore::TryMakeViewFromWorld(World::ToWorldMatrix(object.spawn.transform),inverse))return DocumentError("Level viewpoint placement invertible");found=true;}}
        if(!found)return DocumentError("Level viewpoint local UUID missing");vp.present=true;
        }
    }
    for(std::uint32_t i=0;i<next.initialStreamingCount;++i)for(std::uint32_t j=0;j<next.dependencyCount;++j)if(next.initialStreamingLevels[i]==next.dependencies[j])return DocumentError("Level opening reference is not a technical dependency");
    if(next.dependencyCount+next.initialStreamingCount>64)return DocumentError("Level direct dependency cap",Core::RuntimeResultCode::CapacityExceeded);
    std::sort(next.dependencies.begin(),next.dependencies.begin()+next.dependencyCount,[](auto a,auto b){return a.bytes<b.bytes;});out=next;return Core::RuntimeResult::Success();
}
Core::RuntimeResult Detail::ExactDependencies(const Asset::CookedPayloadView& payload,const Asset::ProjectContentDesc& catalog,const Asset::AssetId* ids,std::size_t count,Asset::AssetKind kind,bool includeOpening){
    if(!catalog.ValidCatalog())return DocumentError("Invalid counted catalog");auto chunk=payload.chunks[1];if(chunk.count!=count)return DocumentError("DEPS exact direct set size");
    std::array<Asset::AssetId,64> sorted{};std::copy_n(ids,count,sorted.begin());std::sort(sorted.begin(),sorted.begin()+count,[](auto a,auto b){return a.bytes<b.bytes;});
    for(std::size_t i=0;i<count;++i){auto ptr=payload.bytes.data+chunk.offset+i*48;Asset::AssetId id;Asset::ContentKey key;std::copy_n(ptr,16,id.bytes.begin());std::copy_n(ptr+16,32,key.bytes.begin());if(id!=sorted[i])return DocumentError("DEPS exact direct AssetId");bool found=false;
        for(const auto& file:catalog.Files())if(file.payload.id==id){const auto k=static_cast<unsigned>(file.payload.kind);if(file.payload.key!=key||(kind==Asset::AssetKind::LevelDocument?file.payload.kind!=kind:!(k>=1&&(k<=3||(includeOpening&&k==5)))))return DocumentError("DEPS catalog kind/key");found=true;break;}if(!found)return DocumentError("DEPS missing catalog AssetId");}
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult DecodeCookedLevel(const Asset::CookedPayloadView& candidate,const Asset::ProjectContentDesc& catalog,LevelDocument& out){
    Asset::CookedPayloadView payload;auto verified=Detail::CheckedPayload(candidate,Asset::AssetKind::LevelDocument,payload);if(!verified)return verified;
    if(payload.descriptor.kind!=Asset::AssetKind::LevelDocument||payload.chunkCount!=2)return DocumentError("Level envelope kind/chunks");auto c=payload.chunks[0];WorldValue value;auto result=DecodeWorldValue({payload.bytes.data+c.offset,static_cast<std::size_t>(c.length)},value);if(!result)return result;LevelDocument next;result=DecodeLevelDocument(value,next);if(!result)return result;
    std::array<Asset::AssetId,64> direct=next.dependencies;auto count=next.dependencyCount;
    for(std::uint32_t i=0;i<next.initialStreamingCount;++i){if(next.initialStreamingLevels[i]==payload.descriptor.id)return DocumentError("Level self reference");direct[count++]=next.initialStreamingLevels[i];}
    // Validate the two semantic sets independently before the exact union check.
    for(std::uint32_t i=0;i<count;++i){bool found=false;for(const auto& file:catalog.Files())if(file.payload.id==direct[i]){auto kind=static_cast<unsigned>(file.payload.kind);found=i<next.dependencyCount?(kind>=1&&kind<=3):kind==5;break;}if(!found)return DocumentError("Level dependency catalog kind");}
    // ExactDependencies' generic union kind permits technical and Level entries;
    // the semantic partition above is deliberately owned here, not in Asset.
    result=Detail::ExactDependencies(payload,catalog,direct.data(),count,Asset::AssetKind::Mesh,true);if(result)out=next;return result;
}
}
