#include "WorldLevelCooker.h"
#include "HostFilePath.h"
#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>
namespace JetEngine::SceneFramework::Host {
namespace {
using Bytes=std::vector<std::uint8_t>;namespace fs=std::filesystem;
// Host-only bounded JSON manifest reader. It never enters Runtime or public
// gameplay headers, and does not execute project/build metadata.
struct Json {enum Type{Null,Text,Number,Array,Table,Boolean} type=Null;std::string text;std::vector<Json> array;std::map<std::string,Json> table;
    const Json& At(const char* key)const{auto i=table.find(key);if(i==table.end())throw std::runtime_error(std::string("manifest missing ")+key);return i->second;}
    std::string String()const{if(type!=Text)throw std::runtime_error("manifest string type");return text;}
    std::uint64_t UInt()const{if(type!=Number||text.empty()||text.find_first_not_of("0123456789")!=std::string::npos)throw std::runtime_error("manifest unsigned integer");return std::stoull(text);}
};
struct JsonReader {
    std::string_view input;std::size_t at=0;unsigned nodes=0;
    void Space(){while(at<input.size()&&(input[at]==' '||input[at]=='\n'||input[at]=='\r'||input[at]=='\t'))++at;}
    char Take(){if(at==input.size())throw std::runtime_error("manifest truncated");return input[at++];}
    bool Eat(char c){Space();if(at<input.size()&&input[at]==c){++at;return true;}return false;}
    std::string String(){if(!Eat('"'))throw std::runtime_error("manifest string");std::string s;for(;;){char c=Take();if(c=='"')break;if(static_cast<unsigned char>(c)<32)throw std::runtime_error("manifest control");if(c=='\\'){c=Take();if(c=='n')c='\n';else if(c=='r')c='\r';else if(c=='t')c='\t';else if(c!='"'&&c!='\\'&&c!='/')throw std::runtime_error("manifest escape");}s+=c;if(s.size()>4096)throw std::runtime_error("manifest string size");}if(!ValidUtf8(s))throw std::runtime_error("manifest UTF-8");return s;}
    Json Read(unsigned depth=0){Space();if(depth>16||++nodes>8192||at==input.size())throw std::runtime_error("manifest depth/nodes");Json v;char c=input[at];
        if(c=='"'){v.type=Json::Text;v.text=String();}
        else if(Eat('{')){v.type=Json::Table;if(!Eat('}'))for(;;){auto key=String();if(!Eat(':'))throw std::runtime_error("manifest colon");if(!v.table.emplace(key,Read(depth+1)).second)throw std::runtime_error("manifest duplicate key");if(Eat('}'))break;if(!Eat(','))throw std::runtime_error("manifest comma");}}
        else if(Eat('[')){v.type=Json::Array;if(!Eat(']'))for(;;){v.array.push_back(Read(depth+1));if(Eat(']'))break;if(!Eat(','))throw std::runtime_error("manifest comma");}}
        else {auto start=at;while(at<input.size()&&input[at]!=','&&input[at]!=']'&&input[at]!='}'&&input[at]!=' '&&input[at]!='\r'&&input[at]!='\n'&&input[at]!='\t')++at;v.text=input.substr(start,at-start);v.type=v.text=="true"||v.text=="false"?Json::Boolean:v.text=="null"?Json::Null:Json::Number;if(v.type==Json::Number)(void)v.UInt();}return v;
    }
};
std::string Q(std::string_view s){std::string out="\"";for(char c:s){if(c=='\\'||c=='"')out+='\\';if(c=='\n')out+="\\n";else if(c=='\r')out+="\\r";else if(c=='\t')out+="\\t";else out+=c;}return out+'"';}
void U32(Bytes& out,std::uint32_t v){for(unsigned i=0;i<4;++i)out.push_back(static_cast<std::uint8_t>(v>>(8*i)));}
void U64(Bytes& out,std::uint64_t v){for(unsigned i=0;i<8;++i)out.push_back(static_cast<std::uint8_t>(v>>(8*i)));}
template<class T>void Raw(Bytes& out,const T& v){out.insert(out.end(),v.begin(),v.end());}
void Component(Bytes& out,std::string_view s){U64(out,s.size());out.insert(out.end(),s.begin(),s.end());}
struct Record {Asset::CookedPayloadDesc desc{};std::string path;Bytes bytes;std::vector<Asset::AssetId> dependencies;bool selected=false;};
std::string RecordJson(const Record& r){std::string s="{\"Id\":"+Q(Asset::ToString(r.desc.id))+",\"Kind\":"+std::to_string(static_cast<unsigned>(r.desc.kind))+",\"Key\":"+Q(Asset::ToString(r.desc.key))+",\"Digest\":"+Q(Asset::ToString(r.desc.digest))+",\"Path\":"+Q(r.path)+",\"ByteSize\":"+std::to_string(r.desc.byteSize)+",\"Dependencies\":[";for(std::size_t i=0;i<r.dependencies.size();++i){if(i)s+=',';s+=Q(Asset::ToString(r.dependencies[i]));}return s+"]}";}
std::string JsonText(const Json& v){if(v.type==Json::Text)return Q(v.text);if(v.type==Json::Number||v.type==Json::Boolean||v.type==Json::Null)return v.text;std::string s=v.type==Json::Array?"[":"{";bool first=true;if(v.type==Json::Array)for(auto& child:v.array){if(!first)s+=',';first=false;s+=JsonText(child);}else for(auto& pair:v.table){if(!first)s+=',';first=false;s+=Q(pair.first)+":"+JsonText(pair.second);}return s+(v.type==Json::Array?"]":"}");}
void Check(Core::RuntimeResult r){if(!r)throw std::runtime_error(r.Stage()+": "+r.Message());}
Bytes ReadBytes(const fs::path& path,std::uint64_t maximum=64*1024*1024){auto size=fs::file_size(HostFilePath(path));if(size>maximum)throw std::runtime_error("cook input size cap");std::ifstream in(HostFilePath(path),std::ios::binary);Bytes out(static_cast<std::size_t>(size));if(size&&!in.read(reinterpret_cast<char*>(out.data()),static_cast<std::streamsize>(size)))throw std::runtime_error("cook input read");return out;}
void WriteBytes(const fs::path& path,const Bytes& bytes){Check(WriteChanged(path,{reinterpret_cast<const char*>(bytes.data()),bytes.size()}));}
Record Envelope(Asset::AssetId id,Asset::AssetKind kind,const Bytes& body,std::vector<Asset::AssetId> deps,const std::map<std::string,Record>& records,std::string_view platform){
    std::sort(deps.begin(),deps.end(),[](auto a,auto b){return a.bytes<b.bytes;});Bytes edges;for(auto dep:deps){auto i=records.find(Asset::ToString(dep));if(i==records.end())throw std::runtime_error("missing direct dependency "+Asset::ToString(dep));Raw(edges,dep.bytes);Raw(edges,i->second.desc.key.bytes);}
    Bytes canonical;Component(canonical,"JetWorldLevelCook/1");U32(canonical,static_cast<std::uint32_t>(kind));U32(canonical,1);Component(canonical,std::string("LevelStreaming-")+std::string(platform));U64(canonical,body.size());Raw(canonical,body);U32(canonical,static_cast<std::uint32_t>(deps.size()));U64(canonical,edges.size());Raw(canonical,edges);
    Record out;out.desc.id=id;out.desc.kind=kind;out.desc.key=Asset::ComputeSha256({canonical.data(),canonical.size()});out.dependencies=std::move(deps);out.path="Definitions/"+Asset::ToString(id)+".jec";
    auto& b=out.bytes;Raw(b,std::string("JETCOOK2"));U32(b,2);U32(b,96);Raw(b,id.bytes);Raw(b,out.desc.key.bytes);U64(b,160+body.size()+edges.size());U64(b,96);U32(b,2);U32(b,static_cast<std::uint32_t>(kind));U64(b,0);
    U32(b,0x4c415644);U32(b,1);U64(b,160);U64(b,body.size());U32(b,0);U32(b,1);U32(b,0x53504544);U32(b,static_cast<std::uint32_t>(out.dependencies.size()));U64(b,160+body.size());U64(b,edges.size());U32(b,48);U32(b,0);Raw(b,body);Raw(b,edges);
    out.desc.byteSize=b.size();out.desc.digest=Asset::ComputeSha256({b.data(),b.size()});Asset::CookedPayloadView view;Check(Asset::ValidateCookedPayload({b.data(),b.size()},out.desc,{},view));return out;
}
std::vector<std::string> AdditionalRoots(const fs::path& root){std::vector<std::string> roots;if(!fs::exists(root/"Project.psd1"))return roots;std::string text;Check(ReadText(root/"Project.psd1",text));std::size_t begin=0,length=0;Check(ParseAdditionalWorldRoots(text,roots,begin,length));return roots;}
}
Core::RuntimeResult CookProject(const fs::path& projectRoot,std::string_view platform,const fs::path& sourceManifest,const fs::path& targetOutput){
    try{
        const auto root=LogicalFilePath(projectRoot),technicalManifest=LogicalFilePath(sourceManifest),output=LogicalFilePath(targetOutput);
        auto absolute=fs::weakly_canonical(output);bool generated=false,descendant=false;for(const auto& part:absolute){if(generated)descendant=true;if(part=="Intermediate"||part=="DerivedData"||part=="Saved"){generated=true;descendant=false;}}
        if(!generated||!descendant||absolute.filename().empty())return DocumentError("Cook output requires an ignored descendant directory",Core::RuntimeResultCode::InvalidArgument);
        if(platform!="Windows"&&platform!="Android")return DocumentError("Cook platform",Core::RuntimeResultCode::InvalidArgument);
        std::vector<SourceEntry> entries;StartupConfig startup;Check(ValidateProject(root,&entries,&startup));std::map<std::string,SourceEntry> sourceById;for(auto& entry:entries)sourceById.emplace(Asset::ToString(entry.id),entry);
        auto bytes=ReadBytes(technicalManifest,1024*1024);std::string_view text(reinterpret_cast<const char*>(bytes.data()),bytes.size());if(text.substr(0,3)=="\xef\xbb\xbf")text.remove_prefix(3);JsonReader reader{text};auto manifest=reader.Read();reader.Space();if(reader.at!=text.size()||manifest.At("SchemaVersion").UInt()!=1)throw std::runtime_error("technical manifest schema/trailing bytes");
        std::map<std::string,Record> records;std::set<std::string> paths;auto& assets=manifest.At("Assets");if(assets.type!=Json::Array||assets.array.size()>64)throw std::runtime_error("technical catalog cap");
        for(auto& asset:assets.array){Record r;if(!CanonicalId(asset.At("Id").String(),r.desc.id)||!Asset::TryParseContentKey(asset.At("Key").String(),r.desc.key)||!Asset::TryParseContentKey(asset.At("Digest").String(),r.desc.digest))throw std::runtime_error("technical identity/key/digest");auto kind=asset.At("Kind").UInt();if(kind<1||kind>3)throw std::runtime_error("technical kind");r.desc.kind=static_cast<Asset::AssetKind>(kind);r.desc.byteSize=asset.At("ByteSize").UInt();r.path=asset.At("Path").String();if(!Asset::IsPortableCookedPath(r.path.c_str()))throw std::runtime_error("technical path");auto folded=r.path;std::transform(folded.begin(),folded.end(),folded.begin(),[](char c){return c>='A'&&c<='Z'?char(c-'A'+'a'):c;});if(!paths.insert(folded).second)throw std::runtime_error("technical path collision");
            auto base=fs::weakly_canonical(technicalManifest.parent_path()),path=fs::weakly_canonical(base/r.path);auto relative=path.lexically_relative(base);if(relative.empty()||*relative.begin()=="..")throw std::runtime_error("technical path escape");r.bytes=ReadBytes(path);Asset::CookedPayloadView view;Check(Asset::ValidateCookedPayload({r.bytes.data(),r.bytes.size()},r.desc,{},view));
            auto& deps=asset.At("Dependencies");if(deps.type!=Json::Array||deps.array.size()>64)throw std::runtime_error("technical dependency array");for(auto& dep:deps.array){Asset::AssetId id;if(!CanonicalId(dep.String(),id))throw std::runtime_error("technical dependency UUID");r.dependencies.push_back(id);}if(!records.emplace(Asset::ToString(r.desc.id),std::move(r)).second)throw std::runtime_error("duplicate technical AssetId");}
        for(auto& pair:records){auto& record=pair.second;std::vector<Asset::AssetId> actual;
            if(record.desc.kind==Asset::AssetKind::Material){Asset::CookedPayloadView view;Check(Asset::ValidateCookedPayload({record.bytes.data(),record.bytes.size()},record.desc,{},view));auto data=record.bytes.data()+view.chunks[0].offset;auto count=std::uint32_t(data[12])|(std::uint32_t(data[13])<<8)|(std::uint32_t(data[14])<<16)|(std::uint32_t(data[15])<<24);for(std::uint32_t i=0;i<count;++i){Asset::AssetId id;std::copy_n(data+48+i*16,16,id.bytes.begin());auto dependency=records.find(Asset::ToString(id));if(dependency==records.end()||dependency->second.desc.kind!=Asset::AssetKind::Texture)throw std::runtime_error("material texture kind/closure");actual.push_back(id);}}
            if(actual!=record.dependencies)throw std::runtime_error("technical manifest direct edges differ from payload");
        }
        auto roots=AdditionalRoots(root);roots.insert(roots.begin(),startup.gameDefaultWorld);std::set<std::string> cookedWorlds;
        for(const auto& path:roots){Asset::AssetId worldId;Check(ReadIdentity(root,path,Asset::AssetKind::WorldDocument,worldId));if(!cookedWorlds.insert(Asset::ToString(worldId)).second)continue;SourceDocument worldSource;Check(ReadSource(root,path,worldSource));WorldValue wv;Check(DecodeWorldValue({worldSource.body.data(),worldSource.body.size()},wv));WorldDocument world;Check(DecodeWorldDocument(wv,world));std::vector<Asset::AssetId> levelIds;
            for(std::uint32_t i=0;i<world.count;++i){auto id=world.levels[i].asset;levelIds.push_back(id);auto key=Asset::ToString(id);if(records.find(key)!=records.end()){if(records.at(key).desc.kind!=Asset::AssetKind::LevelDocument)throw std::runtime_error("definition/technical identity collision");continue;}auto source=sourceById.find(key);if(source==sourceById.end()||source->second.kind!=Asset::AssetKind::LevelDocument)throw std::runtime_error("missing declared Level");SourceDocument levelSource;Check(ReadSource(root,source->second.path,levelSource));WorldValue lv;Check(DecodeWorldValue({levelSource.body.data(),levelSource.body.size()},lv));LevelDocument level;Check(DecodeLevelDocument(lv,level));
                for(std::uint32_t o=0;o<level.objects.Size();++o){LevelObject object;Check(DecodeLevelObject(level.objects.At(o),object));if(object.spawn.visual.mesh.IsValid()){auto m=records.find(Asset::ToString(object.spawn.visual.mesh)),material=records.find(Asset::ToString(object.spawn.visual.material));if(m==records.end()||material==records.end()||m->second.desc.kind!=Asset::AssetKind::Mesh||material->second.desc.kind!=Asset::AssetKind::Material)throw std::runtime_error("visual mesh/material kind");}}
                for(std::uint32_t d=0;d<level.dependencyCount;++d){auto dependency=records.find(Asset::ToString(level.dependencies[d]));if(dependency==records.end()||static_cast<unsigned>(dependency->second.desc.kind)>3)throw std::runtime_error("Level dependencies must be technical kinds 1..3");}
                records.emplace(key,Envelope(id,Asset::AssetKind::LevelDocument,levelSource.body,{level.dependencies.begin(),level.dependencies.begin()+level.dependencyCount},records,platform));
            }
            if(world.viewpoint.present){auto& record=records.at(Asset::ToString(world.levels[world.viewpoint.slot].asset));WorldValue lv;Check(DecodeWorldValue({record.bytes.data()+160,record.bytes.size()-160-record.dependencies.size()*48},lv));LevelDocument level;Check(DecodeLevelDocument(lv,level));bool found=false;for(std::uint32_t i=0;i<level.objects.Size();++i){LevelObject object;Check(DecodeLevelObject(level.objects.At(i),object));if(object.localId==world.viewpoint.object)found=true;}if(!found)throw std::runtime_error("viewpoint local object not found");}
            if(!records.emplace(Asset::ToString(worldId),Envelope(worldId,Asset::AssetKind::WorldDocument,worldSource.body,levelIds,records,platform)).second)throw std::runtime_error("duplicate World AssetId");
        }
        std::set<std::string> visiting;std::function<void(const std::string&)> select=[&](const std::string& id){auto at=records.find(id);if(at==records.end())throw std::runtime_error("package missing dependency "+id);if(visiting.count(id))throw std::runtime_error("package dependency cycle");if(at->second.selected)return;visiting.insert(id);for(auto dep:at->second.dependencies)select(Asset::ToString(dep));visiting.erase(id);at->second.selected=true;};for(auto& id:cookedWorlds)select(id);
        std::vector<const Record*> selected;for(auto& pair:records)if(pair.second.selected)selected.push_back(&pair.second);if(selected.size()>64)throw std::runtime_error("merged catalog >64 files");
        auto& shaders=manifest.At("Shaders");if(shaders.type!=Json::Array||shaders.array.size()>2)throw std::runtime_error("merged shader cap");
        Asset::AssetId boot;Check(ReadIdentity(root,startup.gameDefaultWorld,Asset::AssetKind::WorldDocument,boot));std::string result="{\"SchemaVersion\":1,\"Profile\":"+Q(std::string("LevelStreaming-")+std::string(platform))+",\"StartupWorld\":"+Q(Asset::ToString(boot))+",\"WorldRoots\":[";bool first=true;for(auto& id:cookedWorlds){if(!first)result+=',';first=false;result+=Q(id);}result+="],\"Assets\":[";std::string index;
        for(std::size_t i=0;i<selected.size();++i){const auto& r=*selected[i];if(i)result+=',';result+=RecordJson(r);index+=r.path+" "+std::to_string(static_cast<unsigned>(r.desc.kind))+" "+Asset::ToString(r.desc.id)+" "+Asset::ToString(r.desc.key)+" "+Asset::ToString(r.desc.digest)+" "+std::to_string(r.desc.byteSize)+"\n";}
        result+="],\"Shaders\":"+JsonText(shaders)+"}\n";
        // Validate the complete closure before writing any success marker. The
        // caller stages this directory transactionally before package replace.
        bool unchanged=fs::is_regular_file(output/"manifest.json");
        if(unchanged){auto prior=ReadBytes(output/"manifest.json",1024*1024);unchanged=std::string_view(reinterpret_cast<const char*>(prior.data()),prior.size())==result;}
        for(auto* record:selected)if(unchanged)unchanged=fs::is_regular_file(output/record->path)&&ReadBytes(output/record->path)==record->bytes;
        if(unchanged)return Core::RuntimeResult::Success();
        static std::uint64_t sequence=0;auto pending=output;pending+=".pending-"+std::to_string(++sequence)+".tmp";auto previous=output;previous+=".previous.tmp";
        if(fs::exists(pending)||fs::exists(previous))throw std::runtime_error("interrupted cook transaction requires inspection");
        struct PendingCleanup {fs::path path;~PendingCleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{pending};
        for(auto* record:selected){auto destination=pending/record->path;WriteBytes(destination,record->bytes);if(fs::is_regular_file(output/record->path)&&ReadBytes(output/record->path)==record->bytes)fs::last_write_time(destination,fs::last_write_time(output/record->path));}
        Check(WriteChanged(pending/"index.txt",index));Check(WriteChanged(pending/"manifest.json",result));
        const bool existing=fs::exists(output);if(existing)fs::rename(output,previous);
        try{fs::rename(pending,output);}catch(...){if(existing)fs::rename(previous,output);throw;}
        if(existing){std::error_code ignored;fs::remove_all(previous,ignored);}return Core::RuntimeResult::Success();
    }catch(const std::exception& e){return DocumentError(std::string("Cook: ")+e.what());}
}
}
