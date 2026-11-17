#include "SourceDocumentParser.h"
#include "StartupConfigParser.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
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
bool Normalize(toml::table& table,Asset::AssetKind kind){
    const auto levelVersion=table["version"].value<std::int64_t>();
    const bool componentSchema=kind==Asset::AssetKind::LevelDocument&&levelVersion&&(*levelVersion==3||*levelVersion==4);
    if(!componentSchema)if(auto* vp=table["viewpoint"].as_table())if(!NormalizeFloats(*vp,{"verticalFovRadians","nearPlane","farPlane"}))return false;
    if(kind==Asset::AssetKind::LevelDocument)if(auto* objects=table["objects"].as_array())for(auto& object:*objects){auto* t=object.as_table();if(!t)return false;auto* transform=(*t)["transform"].as_table();if(!transform||!NormalizeTransform(*transform))return false;
        if(componentSchema)if(auto* components=(*t)["components"].as_array())for(auto& component:*components){auto* c=component.as_table();if(!c)return false;
            if(auto* scene=(*c)["scene"].as_table())if(auto* local=(*scene)["transform"].as_table())if(!NormalizeTransform(*local))return false;
            if((*c)["type"].value<std::string>()=="jet.camera")if(auto* data=(*c)["data"].as_table())if(!NormalizeFloats(*data,{"verticalFovRadians","nearPlane","farPlane"}))return false;
        }
    }return true;
}
Core::RuntimeResult ResolvePath(toml::table& table,std::string_view key,const ResolveSource& resolve){
    auto path=table[key].value<std::string>();if(!path||!PortableSourcePath(*path)||!resolve)return DocumentError("World source Level path/resolver");Asset::AssetId id;auto result=resolve(*path,id);if(!result)return result;if(!id.IsValid())return DocumentError("World source Level sidecar");table.insert_or_assign(key,Asset::ToString(id));return Core::RuntimeResult::Success();
}
}
Core::RuntimeResult ParseSource(std::string_view text,Asset::AssetKind kind,const ResolveSource& resolve,SourceDocument& out){
    if(text.size()>=3&&text.substr(0,3)=="\xef\xbb\xbf")text.remove_prefix(3);
    if(text.size()>1024*1024||!ValidUtf8(text))return DocumentError("Source UTF-8/1 MiB limit");
    auto parsed=toml::parse(text);if(!parsed)return DocumentError("Source TOML 1.0 parse: "+std::string(parsed.error().description()).substr(0,128));
    auto table=std::move(parsed).table();if(kind!=Asset::AssetKind::WorldDocument&&kind!=Asset::AssetKind::LevelDocument)return DocumentError("Source kind");if(!Normalize(table,kind))return DocumentError("Source finite float32 transform/projection");
    SourceDocument next;next.kind=kind;std::ostringstream source;source<<toml::toml_formatter{table}<<'\n';next.canonical=source.str();
    if(kind==Asset::AssetKind::WorldDocument){auto result=ResolvePath(table,"persistentLevel",resolve);if(!result)return result;if(auto* slots=table["levels"].as_array())for(auto& slot:*slots){auto* entry=slot.as_table();if(!entry)return DocumentError("World levels entry");result=ResolvePath(*entry,"asset",resolve);if(!result)return result;}}
    else if(auto* initial=table["initialStreamingLevels"].as_array()){
        const auto version=table["version"].value<std::int64_t>();
        if(!version||(*version!=2&&*version!=3&&*version!=4)||initial->size()>3)return DocumentError("Level initial streams require v2/v3/v4 and <=3 entries");
        toml::array ids;for(auto& entry:*initial){auto path=entry.value<std::string>();if(!path||!PortableSourcePath(*path)||path->size()<9||path->substr(path->size()-9)!=".jetlevel"||!resolve)return DocumentError("Level initial stream path/resolver");Asset::AssetId id;auto r=resolve(*path,id);if(!r)return r;if(!id.IsValid())return DocumentError("Level initial stream sidecar");ids.push_back(Asset::ToString(id));}table.insert_or_assign("initialStreamingLevels",std::move(ids));
    }
    if(!Encode(table,next.body))return DocumentError("Source custom value type/UTF-8/size/depth");WorldValue value;auto result=DecodeWorldValue({next.body.data(),next.body.size()},value);if(!result)return result;
    if(kind==Asset::AssetKind::WorldDocument){WorldDocument doc;result=DecodeWorldDocument(value,doc);}else{LevelDocument doc;result=DecodeLevelDocument(value,doc);}if(!result)return result;out=std::move(next);return Core::RuntimeResult::Success();
}
Core::RuntimeResult ParseSidecar(std::string_view text,Asset::AssetKind kind,Asset::AssetId& out){
    if(kind!=Asset::AssetKind::WorldDocument&&kind!=Asset::AssetKind::LevelDocument)return DocumentError("Sidecar expected World/Level kind");
    if(text.size()>=3&&text.substr(0,3)=="\xef\xbb\xbf")text.remove_prefix(3);if(text.size()>4096||!ValidUtf8(text))return DocumentError("Sidecar UTF-8/size");auto parsed=toml::parse(text);if(!parsed)return DocumentError("Sidecar TOML");auto& t=parsed.table();
    auto format=t["format"].value<std::string>(),id=t["assetId"].value<std::string>(),name=t["kind"].value<std::string>();auto version=t["version"].value<std::int64_t>();Asset::AssetId next;
    if(t.size()!=4||!format||*format!="jetasset"||!version||*version!=1||!id||!CanonicalId(*id,next)||!name||*name!=(kind==Asset::AssetKind::WorldDocument?"world":"level"))return DocumentError("Sidecar format/version/assetId/kind");out=next;return Core::RuntimeResult::Success();
}
}
