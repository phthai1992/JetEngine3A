#include "SourceDocumentParser.h"
#include "StartupConfigParser.h"
#include "ModelDocument.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <sstream>
namespace JetEngine::SceneFramework::Host {
namespace {
void U32(std::vector<std::uint8_t>& out,std::uint32_t n){for(unsigned i=0;i<4;++i)out.push_back(static_cast<std::uint8_t>(n>>(8*i)));}
bool Encode(const toml::node& value,std::vector<std::uint8_t>& out,unsigned depth=0){
    if(depth>16||out.size()>1024*1024)return false;
    if(auto* v=value.as_boolean()){out.push_back(1);out.push_back(v->get()?1:0);}
    else if(auto* v=value.as_integer()){out.push_back(2);auto n=static_cast<std::uint64_t>(v->get());for(unsigned i=0;i<8;++i)out.push_back(static_cast<std::uint8_t>(n>>(8*i)));}
    else if(auto* v=value.as_floating_point()){double number=v->get();if(!std::isfinite(number))return false;out.push_back(3);std::uint64_t bits;std::memcpy(&bits,&number,8);for(unsigned i=0;i<8;++i)out.push_back(static_cast<std::uint8_t>(bits>>(8*i)));}
    else if(auto* v=value.as_string()){auto& s=v->get();if(s.size()>4096||!ValidUtf8(s))return false;out.push_back(4);U32(out,static_cast<std::uint32_t>(s.size()));out.insert(out.end(),s.begin(),s.end());}
    else if(auto* a=value.as_array()){out.push_back(5);U32(out,static_cast<std::uint32_t>(a->size()));for(auto& item:*a)if(!Encode(item,out,depth+1))return false;}
    else if(auto* table=value.as_table()){out.push_back(6);U32(out,static_cast<std::uint32_t>(table->size()));for(auto& pair:*table){auto key=pair.first.str();if(key.size()>64||!ValidUtf8(key))return false;U32(out,static_cast<std::uint32_t>(key.size()));out.insert(out.end(),key.begin(),key.end());if(!Encode(pair.second,out,depth+1))return false;}}
    else return false;
    return out.size()<=1024*1024;
}
bool NormalizeFloats(toml::table& t,std::initializer_list<const char*> keys){
    for(auto key:keys){auto v=t[key].value<double>();if(!v||!std::isfinite(*v)||!std::isfinite(static_cast<float>(*v)))return false;t.insert_or_assign(key,double(static_cast<float>(*v)));}return true;
}
bool NormalizeTransform(toml::table& transform){
    for(auto key:{"translation","rotation","scale"}){auto* values=transform[key].as_array();if(!values)return false;toml::array normalized;for(auto& value:*values){auto v=value.value<double>();if(!v||!std::isfinite(*v)||!std::isfinite(static_cast<float>(*v)))return false;normalized.push_back(double(static_cast<float>(*v)));}transform.insert_or_assign(key,std::move(normalized));}return true;
}
bool Normalize(toml::table& table,Asset::AssetKind kind,std::string& detail){
    if(kind==Asset::AssetKind::ModelDocument){
        if(auto* nodes=table["nodes"].as_array()){
            for(std::size_t i=0;i<nodes->size();++i){
                auto* t=(*nodes)[i].as_table();if(!t){detail="Model node #"+std::to_string(i)+" table";return false;}
                auto* transform=(*t)["transform"].as_table();if(!transform||!NormalizeTransform(*transform)){
                    auto nk=(*t)["key"].value<std::string>().value_or("");
                    detail="Model node #"+std::to_string(i)+(nk.empty()?"":" ("+nk.substr(0,32)+")")+" transform finite float32";return false;
                }
            }
        }
        return true;
    }
    const auto levelVersion=table["version"].value<std::int64_t>();
    const bool componentSchema=kind==Asset::AssetKind::LevelDocument&&levelVersion&&(*levelVersion==3||*levelVersion==4);
    if(!componentSchema)if(auto* vp=table["viewpoint"].as_table())if(!NormalizeFloats(*vp,{"verticalFovRadians","nearPlane","farPlane"})){detail="Viewpoint finite float32 projection";return false;}
    if(kind==Asset::AssetKind::LevelDocument)if(auto* objects=table["objects"].as_array())for(std::size_t oi=0;oi<objects->size();++oi){auto* t=(*objects)[oi].as_table();if(!t){detail="Object #"+std::to_string(oi)+" table";return false;}auto* transform=(*t)["transform"].as_table();if(!transform||!NormalizeTransform(*transform)){detail="Object #"+std::to_string(oi)+" transform finite float32";return false;}
        if(componentSchema)if(auto* components=(*t)["components"].as_array())for(std::size_t ci=0;ci<components->size();++ci){auto* c=(*components)[ci].as_table();if(!c){detail="Object #"+std::to_string(oi)+" component #"+std::to_string(ci);return false;}
            const auto ck=(*c)["key"].value<std::string>().value_or("");
            if(auto* scene=(*c)["scene"].as_table())if(auto* local=(*scene)["transform"].as_table())if(!NormalizeTransform(*local)){detail="Object #"+std::to_string(oi)+" component "+(ck.empty()?"#"+std::to_string(ci):ck.substr(0,32))+" transform";return false;}
            if((*c)["type"].value<std::string>()=="jet.camera")if(auto* data=(*c)["data"].as_table())if(!NormalizeFloats(*data,{"verticalFovRadians","nearPlane","farPlane"})){detail="Object #"+std::to_string(oi)+" camera "+(ck.empty()?"#"+std::to_string(ci):ck.substr(0,32))+" projection";return false;}
        }
        if(levelVersion&&*levelVersion==4){
            if(auto* model=(*t)["model"].as_table()){
                if(auto* ovs=(*model)["nodeOverrides"].as_array())for(std::size_t ri=0;ri<ovs->size();++ri){
                    auto* o=(*ovs)[ri].as_table();if(!o){detail="Object #"+std::to_string(oi)+" nodeOverride #"+std::to_string(ri);return false;}
                    if(auto* ot=(*o)["transform"].as_table())if(!NormalizeTransform(*ot)){
                        const auto nk=(*o)["node"].value<std::string>().value_or("");
                        detail="Object #"+std::to_string(oi)+" nodeOverride "+(nk.empty()?"#"+std::to_string(ri):nk.substr(0,32))+" transform";return false;
                    }
                }
            }
        }
    }return true;
}
Core::RuntimeResult ResolvePath(toml::table& table,std::string_view key,const ResolveSource& resolve,std::string_view suffix=""){
    auto path=table[key].value<std::string>();
    if(!path||!PortableSourcePath(*path)||(!suffix.empty()&&(path->size()<suffix.size()||path->substr(path->size()-suffix.size())!=suffix))||!resolve)return DocumentError("Source path/resolver for field "+std::string(key));
    Asset::AssetId id;auto result=resolve(*path,id);if(!result)return result;if(!id.IsValid())return DocumentError("Source sidecar for field "+std::string(key));table.insert_or_assign(key,Asset::ToString(id));return Core::RuntimeResult::Success();
}
}
Core::RuntimeResult ParseSource(std::string_view text,Asset::AssetKind kind,const ResolveSource& resolve,SourceDocument& out){
    if(text.size()>=3&&text.substr(0,3)=="\xef\xbb\xbf")text.remove_prefix(3);
    if(text.size()>1024*1024||!ValidUtf8(text))return DocumentError("Source UTF-8/1 MiB limit",text.size()>1024*1024?Core::RuntimeResultCode::CapacityExceeded:Core::RuntimeResultCode::DataInvalid);
    auto parsed=toml::parse(text);if(!parsed)return DocumentError("Source TOML 1.0 parse: "+std::string(parsed.error().description()).substr(0,128));
    auto table=std::move(parsed).table();
    if(kind!=Asset::AssetKind::WorldDocument&&kind!=Asset::AssetKind::LevelDocument&&kind!=Asset::AssetKind::ModelDocument)return DocumentError("Source kind");
    std::string normDetail;if(!Normalize(table,kind,normDetail))return DocumentError(normDetail.empty()?"Source finite float32 transform/projection":normDetail);
    SourceDocument next;next.kind=kind;std::ostringstream source;source<<toml::toml_formatter{table}<<'\n';next.canonical=source.str();
    if(kind==Asset::AssetKind::WorldDocument){
        auto result=ResolvePath(table,"persistentLevel",resolve);if(!result)return result;
        if(auto* slots=table["levels"].as_array())for(auto& slot:*slots){auto* entry=slot.as_table();if(!entry)return DocumentError("World levels entry");result=ResolvePath(*entry,"asset",resolve);if(!result)return result;}
    }else if(kind==Asset::AssetKind::LevelDocument){
        const auto version=table["version"].value<std::int64_t>();
        if(auto* initial=table["initialStreamingLevels"].as_array()){
            if(!version||(*version!=2&&*version!=3&&*version!=4)||initial->size()>3)return DocumentError("Level initial streams require v2/v3/v4 and <=3 entries");
            toml::array ids;for(auto& entry:*initial){auto path=entry.value<std::string>();if(!path||!PortableSourcePath(*path)||path->size()<9||path->substr(path->size()-9)!=".jetlevel"||!resolve)return DocumentError("Level initial stream path/resolver");Asset::AssetId id;auto r=resolve(*path,id);if(!r)return r;if(!id.IsValid())return DocumentError("Level initial stream sidecar");ids.push_back(Asset::ToString(id));}
            table.insert_or_assign("initialStreamingLevels",std::move(ids));
        }
        if(version&&*version==4){
            if(auto* pms=table["preparedModels"].as_array()){
                if(pms->size()>64)return DocumentError("Level v4 preparedModels cap",Core::RuntimeResultCode::CapacityExceeded);
                toml::array ids;for(auto& entry:*pms){auto path=entry.value<std::string>();if(!path||!PortableSourcePath(*path)||path->size()<9||path->substr(path->size()-9)!=".jetmodel"||!resolve)return DocumentError("Level v4 preparedModels .jetmodel path/resolver");Asset::AssetId id;auto r=resolve(*path,id);if(!r)return r;if(!id.IsValid())return DocumentError("Level v4 preparedModels sidecar");ids.push_back(Asset::ToString(id));}
                table.insert_or_assign("preparedModels",std::move(ids));
            }
            if(auto* objs=table["objects"].as_array()){
                for(auto& object:*objs){
                    auto* ot=object.as_table();if(!ot)continue;
                    if(auto* m=(*ot)["model"].as_table()){
                        auto r=ResolvePath(*m,"asset",resolve,".jetmodel");if(!r)return r;
                    }
                }
            }
        }
    }
    if(!Encode(table,next.body))return DocumentError("Source custom value type/UTF-8/size/depth");
    WorldValue value;auto result=DecodeWorldValue({next.body.data(),next.body.size()},value);if(!result)return result;
    if(kind==Asset::AssetKind::WorldDocument){WorldDocument doc;result=DecodeWorldDocument(value,doc);}
    else if(kind==Asset::AssetKind::LevelDocument){LevelDocument doc;result=DecodeLevelDocument(value,doc);}
    else{auto storage=std::make_unique<ModelDecodedStorage>();ModelDocument doc;result=DecodeModelDocumentStorage(value,*storage,doc);}
    if(!result)return result;
    out=std::move(next);return Core::RuntimeResult::Success();
}
Core::RuntimeResult ParseSidecar(std::string_view text,Asset::AssetKind kind,Asset::AssetId& out){
    if(kind!=Asset::AssetKind::WorldDocument&&kind!=Asset::AssetKind::LevelDocument&&kind!=Asset::AssetKind::ModelDocument)return DocumentError("Sidecar expected World/Level/Model kind");
    if(text.size()>=3&&text.substr(0,3)=="\xef\xbb\xbf")text.remove_prefix(3);if(text.size()>4096||!ValidUtf8(text))return DocumentError("Sidecar UTF-8/size");auto parsed=toml::parse(text);if(!parsed)return DocumentError("Sidecar TOML");auto& t=parsed.table();
    auto format=t["format"].value<std::string>(),id=t["assetId"].value<std::string>(),name=t["kind"].value<std::string>();auto version=t["version"].value<std::int64_t>();Asset::AssetId next;
    const char* expectedKind=kind==Asset::AssetKind::WorldDocument?"world":(kind==Asset::AssetKind::ModelDocument?"model":"level");
    if(t.size()!=4||!format||*format!="jetasset"||!version||*version!=1||!id||!CanonicalId(*id,next)||!name||*name!=expectedKind)return DocumentError("Sidecar format/version/assetId/kind");out=next;return Core::RuntimeResult::Success();
}
}
