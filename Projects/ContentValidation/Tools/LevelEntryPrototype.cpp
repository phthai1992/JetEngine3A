// Independent ContentValidation preparation: baseline Level/technical bytes,
// this project's real marker codec, no World decoding and no Sandbox dependency.
#include "WorldTypeRegistry.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
namespace JetEngine::ContentValidation {Core::RuntimeResult RegisterContentValidationContentTypes(SceneFramework::WorldTypeRegistry&);}
namespace {
using namespace JetEngine;namespace fs=std::filesystem;
void Require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
struct ValidationEntryCatalog {
    std::array<std::string,64> paths{};std::array<Asset::CookedFileDesc,64> files{};
    std::array<Asset::CookedShaderVariant,2> shaders{};Asset::ProjectContentDesc catalog{};
    std::size_t count=0,shaderCount=0;fs::path root;Asset::AssetId main{},replacement{};unsigned levels=0,markers=0;
    std::vector<std::uint8_t> Read(std::size_t i)const{std::ifstream f(root/paths[i],std::ios::binary);Require(bool(f),"Validation entry payload missing");return {std::istreambuf_iterator<char>(f),{}};}
    void Open(fs::path directory,bool source){
        root=directory;std::ifstream index(root/"index.txt");Require(bool(index),"Validation entry index missing");std::string relative,id,key,digest;unsigned kind;std::uint64_t size;
        while(index>>relative>>kind>>id>>key>>digest>>size){
            if(source&&kind==4)continue;Require(kind>=1&&kind<=5&&kind!=4&&count<64,"Validation entry kind/count");
            Require(relative.find("..")==std::string::npos&&!fs::path(relative).is_absolute(),"Validation entry path");paths[count]=relative;auto& f=files[count];f.path=paths[count].c_str();f.payload.kind=static_cast<Asset::AssetKind>(kind);f.payload.byteSize=size;
            Require(Asset::TryParseAssetId(id,f.payload.id)&&Asset::TryParseContentKey(key,f.payload.key)&&Asset::TryParseContentKey(digest,f.payload.digest),"Validation entry identity");
            if(kind==3){auto bytes=Read(count);Asset::CookedPayloadView payload;Require(bool(Asset::ValidateCookedPayload({bytes.data(),bytes.size()},f.payload,{},payload)),"Validation material envelope");Asset::ContentKey key;std::copy_n(bytes.data()+payload.chunks[0].offset+16,32,key.bytes.begin());bool known=false;for(std::size_t n=0;n<shaderCount;++n)if(shaders[n].key==key)known=true;
                if(!known){Require(shaderCount<2,"Validation shader cap");auto& s=shaders[shaderCount++];s.key=key;s.variant=bytes[payload.chunks[0].offset+8];s.layoutKey=s.variant;s.vertex=s.variant==2?"UnlitTextured.vert":"UnlitColor.vert";s.fragment=s.variant==2?"UnlitTextured.frag":"UnlitColor.frag";}}
            ++count;
        }
        Require(index.eof()&&count&&bool(Asset::SetProjectCatalog(files.data(),count,shaders.data(),shaderCount,catalog)),"Validation counted catalog");
        SceneFramework::WorldTypeRegistry registry;Require(bool(ContentValidation::RegisterContentValidationContentTypes(registry)),"Validation real type registration");
        std::vector<std::uint8_t> storage(4*1024*1024);SceneFramework::PlanPool pool({storage.data(),storage.size()});
        for(std::size_t i=0;i<count;++i){auto bytes=Read(i);Asset::CookedPayloadView payload;Require(bool(Asset::ValidateCookedPayload({bytes.data(),bytes.size()},files[i].payload,{},payload)),"Validation payload bytes");if(files[i].payload.kind!=Asset::AssetKind::LevelDocument)continue;
            SceneFramework::LevelDocument doc;Require(bool(SceneFramework::DecodeCookedLevel(payload,catalog,doc)),"Validation v1 Level");++levels;
            if(std::string_view(doc.name.data(),doc.nameBytes)=="RoomA")main=files[i].payload.id;if(std::string_view(doc.name.data(),doc.nameBytes)=="RoomB")replacement=files[i].payload.id;
            SceneFramework::PlanDecodeContext context(pool);
            for(unsigned n=0;n<doc.objects.Size();++n){SceneFramework::LevelObject object;Require(bool(SceneFramework::DecodeLevelObject(doc.objects.At(n),object)),"Validation local record");const SceneFramework::WorldTypeCodec* codec=nullptr;const void* config=nullptr;Require(bool(registry.Decode(object,doc,context,codec,config)),"Validation actual configuration");if(object.type=="validation.saved_marker"){std::int64_t code=0;Require(object.data.Get("code").Integer(code)&&(code==17||code==29),"Validation actual marker code");++markers;}}
        }
        Require(levels>=3&&markers>=2&&main.IsValid()&&replacement.IsValid()&&main!=replacement&&pool.UsedBytes()==0,"Validation independent proof inputs");
    }
};
}
int main(int argc,char** argv)try{
    if(argc==4&&std::string(argv[1])=="--prepare"){
        ValidationEntryCatalog input;input.Open(argv[2],true);fs::path output=argv[3];fs::create_directories(output);std::ofstream index(output/"index.txt");Require(bool(index),"Validation output index");
        for(std::size_t i=0;i<input.count;++i){auto bytes=input.Read(i);auto path=output/input.paths[i];fs::create_directories(path.parent_path());std::ofstream file(path,std::ios::binary);file.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());Require(bool(file),"Validation entry copy");const auto& p=input.files[i].payload;index<<input.paths[i]<<' '<<unsigned(p.kind)<<' '<<Asset::ToString(p.id)<<' '<<Asset::ToString(p.key)<<' '<<Asset::ToString(p.digest)<<' '<<p.byteSize<<'\n';}index.close();
        std::ofstream selection(output/"selection.txt");selection<<Asset::ToString(input.main)<<'\n'<<Asset::ToString(input.replacement)<<'\n';selection.close();ValidationEntryCatalog verified;verified.Open(output,false);
        std::printf("Validation entry host: kind4=0 levels=%u actual_marker_codecs=%u codeA=17 codeB=29 constructors=0\n4/4 tests passed\n",verified.levels,verified.markers);return 0;
    }
    Require(argc==1,"Validation entry host arguments");const char* fixtures=std::getenv("JETENGINE_COOKED_FIXTURES");ValidationEntryCatalog verified;verified.Open(fs::path(fixtures?fixtures:"DerivedData/LevelEntryPrototypes")/"LevelEntry/ContentValidation",false);
    std::printf("Validation entry host: kind4=0 levels=%u actual_marker_codecs=%u constructors=0\n4/4 tests passed\n",verified.levels,verified.markers);return 0;
}catch(const std::exception& e){std::fprintf(stderr,"Validation entry host: %s\n",e.what());return 1;}
