#include "CookedPayload.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <locale>
#include <stdexcept>
#include <string>
#include <vector>
namespace {
using Bytes=std::vector<std::uint8_t>;namespace A=JetEngine::Asset;namespace fs=std::filesystem;
void U32(Bytes& b,std::uint32_t v){for(unsigned i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(v>>(i*8)));}
void U64(Bytes& b,std::uint64_t v){for(unsigned i=0;i<8;++i)b.push_back(static_cast<std::uint8_t>(v>>(i*8)));}
void Float(Bytes& b,float value){static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);if(!std::isfinite(value))throw std::runtime_error("non-finite vertex scalar");std::uint32_t bits=0;std::memcpy(&bits,&value,4);U32(b,bits);}
template<class T>void Raw(Bytes& out,const T& bytes){out.insert(out.end(),bytes.begin(),bytes.end());}
A::ContentKey Hash(const Bytes& bytes){return A::ComputeSha256({bytes.data(),bytes.size()});}
std::string Hex(const A::ContentKey& key){return A::ToString(key);}
Bytes Read(const fs::path& path){std::ifstream file(path,std::ios::binary);if(!file)throw std::runtime_error("source file missing");return {std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};}
void Write(const fs::path& path,const Bytes& bytes){
    if(fs::exists(path)&&Read(path)==bytes)return;
    fs::create_directories(path.parent_path());std::ofstream file(path,std::ios::binary|std::ios::trunc);file.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));if(!file)throw std::runtime_error("output write failed");
}
void Text(const fs::path& path,const std::string& text){Write(path,Bytes(text.begin(),text.end()));}
struct Chunk{std::uint32_t tag,count,stride,aux;Bytes bytes;};
struct Cooked{A::AssetId id;A::ContentKey key,digest;std::uint32_t kind;Bytes bytes;std::string path;std::vector<std::string> dependencies;};
Cooked Encode(A::AssetId id,std::uint32_t kind,const std::vector<Chunk>& chunks,const Bytes& dependency){
    Bytes canonical;const std::string tool="JetEngineAssetCooker/1/";Raw(canonical,tool);Raw(canonical,id.bytes);U32(canonical,kind);
    for(const auto& chunk:chunks){U32(canonical,chunk.tag);U32(canonical,chunk.count);U32(canonical,chunk.stride);U32(canonical,chunk.aux);U64(canonical,chunk.bytes.size());Raw(canonical,chunk.bytes);}Raw(canonical,dependency);
    Cooked out{id,Hash(canonical),{},kind,{},{},{}};const std::string magic="JETCOOK1";Raw(out.bytes,magic);U32(out.bytes,1);U32(out.bytes,96);Raw(out.bytes,id.bytes);Raw(out.bytes,out.key.bytes);
    std::uint64_t length=96+32*chunks.size();for(const auto& chunk:chunks)length+=chunk.bytes.size();U64(out.bytes,length);U64(out.bytes,96);U32(out.bytes,static_cast<std::uint32_t>(chunks.size()));U32(out.bytes,kind);U64(out.bytes,0);
    std::uint64_t offset=96+32*chunks.size();for(const auto& chunk:chunks){U32(out.bytes,chunk.tag);U32(out.bytes,chunk.count);U64(out.bytes,offset);U64(out.bytes,chunk.bytes.size());U32(out.bytes,chunk.stride);U32(out.bytes,chunk.aux);offset+=chunk.bytes.size();}
    for(const auto& chunk:chunks)Raw(out.bytes,chunk.bytes);out.digest=Hash(out.bytes);
    A::CookedPayloadDesc expected{id,out.key,out.digest,static_cast<A::AssetKind>(kind),out.bytes.size()};A::CookedPayloadView view;
    if(!A::ValidateCookedPayload({out.bytes.data(),out.bytes.size()},expected,{},view))throw std::runtime_error("generated payload failed v1 validation");return out;
}
struct Input{A::AssetId mesh,texture,material;std::uint32_t vertexCount=0,indexCount=0,width=0,height=0,colorSpace=0,variant=0;Bytes vertices,pixels;std::vector<std::uint32_t> indices;};
void Expect(std::istream& in,const char* expected){std::string value;if(!(in>>value)||value!=expected)throw std::runtime_error("invalid source grammar");}
std::uint32_t Count(std::istream& in,std::uint32_t maximum){std::uint64_t value=0;if(!(in>>value)||!value||value>maximum)throw std::runtime_error("source count exceeds admission bound");return static_cast<std::uint32_t>(value);}
A::AssetId Id(std::istream& in){std::string text;A::AssetId id;if(!(in>>text)||!A::TryParseAssetId(text,id))throw std::runtime_error("invalid authored AssetId");return id;}
Input Parse(const fs::path& path){
    std::ifstream in(path);in.imbue(std::locale::classic());if(!in)throw std::runtime_error("source missing");Input out;
    Expect(in,"JETSCENE1");Expect(in,"mesh");out.mesh=Id(in);Expect(in,"texture");out.texture=Id(in);Expect(in,"material");out.material=Id(in);
    if(out.mesh==out.texture||out.mesh==out.material||out.texture==out.material)throw std::runtime_error("duplicate authored AssetId");
    Expect(in,"vertices");out.vertexCount=Count(in,1024*1024);out.vertices.reserve(std::size_t(out.vertexCount)*32);
    for(std::uint64_t i=0;i<std::uint64_t(out.vertexCount)*8;++i){float value=0;if(!(in>>value))throw std::runtime_error("invalid vertex scalar");Float(out.vertices,value);}
    Expect(in,"indices");out.indexCount=Count(in,3*1024*1024);if(out.indexCount%3)throw std::runtime_error("indices must form triangles");out.indices.reserve(out.indexCount);
    for(std::uint32_t i=0;i<out.indexCount;++i){std::uint64_t value=0;if(!(in>>value)||value>=out.vertexCount)throw std::runtime_error("index out of bounds");out.indices.push_back(static_cast<std::uint32_t>(value));}
    Expect(in,"image");out.width=Count(in,4096);out.height=Count(in,4096);std::string color;in>>color;if(color!="srgb"&&color!="linear")throw std::runtime_error("unknown color space");out.colorSpace=color=="srgb"?1:0;
    const auto pixels=std::uint64_t(out.width)*out.height*4;if(pixels>64ULL*1024*1024)throw std::runtime_error("texture exceeds source payload bound");out.pixels.reserve(static_cast<std::size_t>(pixels));
    for(std::uint64_t i=0;i<pixels;++i){unsigned value=0;if(!(in>>value)||value>255)throw std::runtime_error("invalid RGBA8 scalar");out.pixels.push_back(static_cast<std::uint8_t>(value));}
    Expect(in,"material_variant");out.variant=Count(in,2);std::string extra;if(in>>extra)throw std::runtime_error("unexpected trailing source field");return out;
}
std::string Argument(int argc,char** argv,const char* name){for(int i=1;i+1<argc;++i)if(std::string(argv[i])==name)return argv[i+1];throw std::runtime_error(std::string("missing argument ")+name);}
}
int main(int argc,char** argv){
    try{
        const auto source=Argument(argc,argv,"--source"),project=Argument(argc,argv,"--project"),platform=Argument(argc,argv,"--platform");
        const fs::path output=Argument(argc,argv,"--out"),shaderRoot=Argument(argc,argv,"--shader-root");
        if(platform!="Windows"&&platform!="Android")throw std::runtime_error("unsupported target platform");
        if(project.empty()||project.size()>64||!std::all_of(project.begin(),project.end(),[](unsigned char c){return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_';}))throw std::runtime_error("invalid project identifier");
        std::string assetSet;bool setSeen=false;for(int i=1;i<argc;++i)if(std::string(argv[i])=="--asset-set"){if(setSeen||i+1==argc||!argv[i+1][0])throw std::runtime_error("missing/duplicate asset-set key");setSeen=true;assetSet=argv[++i];}
        if(!assetSet.empty()&&(assetSet.size()>64||assetSet[0]<'a'||assetSet[0]>'z'||!std::all_of(assetSet.begin(),assetSet.end(),[](char c){return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_';})))throw std::runtime_error("invalid asset-set key");
        const std::string outputProject=assetSet.empty()?project:project+"/"+assetSet;
        const std::string manifestName=assetSet.empty()?project:project+"."+assetSet;
        const auto input=Parse(source);Bytes indices;const auto indexSize=*std::max_element(input.indices.begin(),input.indices.end())<=65535?2U:4U;
        for(auto value:input.indices){if(indexSize==2){indices.push_back(static_cast<std::uint8_t>(value));indices.push_back(static_cast<std::uint8_t>(value>>8));}else U32(indices,value);}
        auto mesh=Encode(input.mesh,1,{{1,input.vertexCount,32,0,input.vertices},{2,input.indexCount,indexSize,0,indices}},{});
        Bytes textureInfo;for(auto value:{input.width,input.height,1U,1U,input.colorSpace,0U,0U,0U})U32(textureInfo,value);
        auto texture=Encode(input.texture,2,{{4,1,32,0,textureInfo},{3,input.height,input.width*4,0,input.pixels}},{});
        const std::string variant=input.variant==1?"UnlitColor":"UnlitTextured";Bytes shaderInput;Raw(shaderInput,std::string("JetEngineShaderABI/1/"));Raw(shaderInput,platform);
        for(const auto& file:{variant+".vert.fsl",variant+".frag.fsl",std::string("Unlit.srt.h"),std::string("shaders.list")}){Raw(shaderInput,file);Raw(shaderInput,Read(shaderRoot/file));}
        const auto shader=Hash(shaderInput);Bytes materialBytes;U64(materialBytes,input.variant);U32(materialBytes,input.variant);U32(materialBytes,input.variant==2?1:0);Raw(materialBytes,shader.bytes);
        Bytes dependency;Raw(dependency,shader.bytes);if(input.variant==2){Raw(materialBytes,input.texture.bytes);Raw(dependency,texture.key.bytes);}
        auto material=Encode(input.material,3,{{5,1,0,0,materialBytes}},dependency);
        if(input.variant==2)material.dependencies.push_back(A::ToString(input.texture));
        std::array<Cooked,3> assets={std::move(mesh),std::move(texture),std::move(material)};const char* names[]={"mesh","texture","material"};
        std::string index,manifest="{\"SchemaVersion\":1,\"Profile\":\"cooker-v1-"+platform+"\",\"Assets\":[";
        for(std::size_t i=0;i<assets.size();++i){auto& asset=assets[i];asset.path=outputProject+"/"+names[i]+".jec";Write(output/asset.path,asset.bytes);
            index+=asset.path+" "+std::to_string(asset.kind)+" "+A::ToString(asset.id)+" "+Hex(asset.key)+" "+Hex(asset.digest)+" "+std::to_string(asset.bytes.size())+"\n";
            if(i)manifest+=",";manifest+="{\"Id\":\""+A::ToString(asset.id)+"\",\"Kind\":"+std::to_string(asset.kind)+",\"Key\":\""+Hex(asset.key)+"\",\"Digest\":\""+Hex(asset.digest)+"\",\"Path\":\""+asset.path+"\",\"ByteSize\":"+std::to_string(asset.bytes.size())+",\"Dependencies\":[";
            for(std::size_t d=0;d<asset.dependencies.size();++d){if(d)manifest+=",";manifest+="\""+asset.dependencies[d]+"\"";}manifest+="]}";
        }
        manifest+="],\"Shaders\":[{\"Key\":\""+Hex(shader)+"\",\"LayoutKey\":"+std::to_string(input.variant)+",\"LayoutVersion\":1,\"Variant\":"+std::to_string(input.variant)+",\"Vertex\":\""+variant+".vert\",\"Fragment\":\""+variant+".frag\"}]}\n";Text(output/(manifestName+".index.txt"),index);Text(output/(manifestName+".manifest.json"),manifest);
        std::cout<<"Cooked "<<project<<" for "<<platform<<"; assets=3; schema=1\n";return 0;
    }catch(const std::exception& failure){std::cerr<<"[AssetCooker.DataInvalid] "<<failure.what()<<"\n";return 2;}
}
