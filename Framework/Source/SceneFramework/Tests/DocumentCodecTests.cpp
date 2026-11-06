#include "WorldValue.h"
#include "WorldTypeRegistry.h"
#include "WorldDocument.h"
#include "TestFramework.h"
#include <array>
#include <stdexcept>
#include <vector>
#include <map>
using namespace JetEngine;
using namespace JetEngine::SceneFramework;
namespace {
using Wire=std::vector<std::uint8_t>;
void Wire32(Wire& out,std::uint32_t n){for(unsigned i=0;i<4;++i)out.push_back(static_cast<std::uint8_t>(n>>(i*8)));}
Wire WireText(std::string_view text){Wire out{4};Wire32(out,static_cast<std::uint32_t>(text.size()));out.insert(out.end(),text.begin(),text.end());return out;}
Wire WireInt(std::uint64_t n){Wire out{2};for(unsigned i=0;i<8;++i)out.push_back(static_cast<std::uint8_t>(n>>(i*8)));return out;}
Wire WireArray(std::initializer_list<Wire> values){Wire out{5};Wire32(out,static_cast<std::uint32_t>(values.size()));for(auto& v:values)out.insert(out.end(),v.begin(),v.end());return out;}
Wire WireTable(std::map<std::string,Wire> fields){Wire out{6};Wire32(out,static_cast<std::uint32_t>(fields.size()));for(auto& field:fields){Wire32(out,static_cast<std::uint32_t>(field.first.size()));out.insert(out.end(),field.first.begin(),field.first.end());out.insert(out.end(),field.second.begin(),field.second.end());}return out;}
Wire EmptyLevel(std::uint32_t version,Wire initial=WireArray({})){return WireTable({{"format",WireText("jetlevel")},{"version",WireInt(version)},{"name",WireText("Main")},{"dependencies",WireArray({})},{"objects",WireArray({})},{"initialStreamingLevels",initial}});}
Wire LevelEnvelope(const Wire& body,Asset::CookedPayloadDesc& descriptor,Asset::AssetId dependency,Asset::ContentKey key){
    Wire out(160,0);auto put=[&](unsigned at,std::uint32_t v){for(unsigned i=0;i<4;++i)out[at+i]=static_cast<std::uint8_t>(v>>(8*i));};std::copy_n("JETCOOK2",8,out.begin());put(8,2);put(12,96);descriptor.id.bytes[0]=9;descriptor.key.bytes[0]=2;descriptor.kind=Asset::AssetKind::LevelDocument;std::copy(descriptor.id.bytes.begin(),descriptor.id.bytes.end(),out.begin()+16);std::copy(descriptor.key.bytes.begin(),descriptor.key.bytes.end(),out.begin()+32);put(64,static_cast<std::uint32_t>(160+body.size()+48));put(72,96);put(80,2);put(84,5);put(96,0x4c415644);put(100,1);put(104,160);put(112,static_cast<std::uint32_t>(body.size()));put(124,1);put(128,0x53504544);put(132,1);put(136,static_cast<std::uint32_t>(160+body.size()));put(144,48);put(152,48);out.insert(out.end(),body.begin(),body.end());out.insert(out.end(),dependency.bytes.begin(),dependency.bytes.end());out.insert(out.end(),key.bytes.begin(),key.bytes.end());descriptor.byteSize=out.size();descriptor.digest=Asset::ComputeSha256({out.data(),out.size()});return out;
}
}
JET_TEST("Level v2 accepts bounded opening references while v1 rejects extensions and failures preserve output") {
    const auto a=WireText("79c77b44-ef79-4b40-a42a-5c1d29b90001"),b=WireText("79c77b44-ef79-4b40-a42a-5c1d29b90002"),c=WireText("79c77b44-ef79-4b40-a42a-5c1d29b90003");
    LevelDocument output;
    for(auto initial:{WireArray({}),WireArray({a}),WireArray({a,b}),WireArray({a,b,c})}){auto bytes=EmptyLevel(2,initial);WorldValue value;JET_CHECK(DecodeWorldValue({bytes.data(),bytes.size()},value));JET_CHECK(DecodeLevelDocument(value,output));}
    output.name[0]='Z';
    for(auto bytes:{EmptyLevel(1),EmptyLevel(3),EmptyLevel(2,WireArray({a,a})),EmptyLevel(2,WireArray({a,b,c,a})),EmptyLevel(2,WireArray({WireInt(1)}))}){WorldValue value;JET_CHECK(DecodeWorldValue({bytes.data(),bytes.size()},value));JET_CHECK(!DecodeLevelDocument(value,output));JET_CHECK(output.name[0]=='Z');}
}
JET_TEST("Cooked Level v2 DEPS is the exact typed union while opening references never cover codec dependencies") {
    const char* text="79c77b44-ef79-4b40-a42a-5c1d29b90001";Asset::AssetId child;JET_CHECK(CanonicalId(text,child));Asset::ContentKey key;key.bytes[0]=4;
    auto body=EmptyLevel(2,WireArray({WireText(text)}));Asset::CookedPayloadDesc descriptor;auto bytes=LevelEnvelope(body,descriptor,child,key);Asset::CookedPayloadView payload;JET_CHECK(Asset::ValidateCookedPayload({bytes.data(),bytes.size()},descriptor,{},payload));
    Asset::CookedFileDesc file{"Cooked/child.jec",descriptor};file.payload.id=child;file.payload.key=key;Asset::ProjectContentDesc catalog;JET_CHECK(Asset::SetProjectCatalog(&file,1,nullptr,0,catalog));LevelDocument output;
    JET_CHECK(DecodeCookedLevel(payload,catalog,output));JET_CHECK(output.semanticVersion==2&&output.dependencyCount==0&&output.initialStreamingCount==1);
    output.name[0]='Z';file.payload.kind=Asset::AssetKind::Mesh;JET_CHECK(!DecodeCookedLevel(payload,catalog,output));JET_CHECK(output.name[0]=='Z');file.payload.kind=Asset::AssetKind::LevelDocument;file.payload.key.bytes[0]^=1;JET_CHECK(!DecodeCookedLevel(payload,catalog,output));file.payload.key=key;file.payload.id.bytes[0]^=1;JET_CHECK(!DecodeCookedLevel(payload,catalog,output));
    auto v1=WireTable({{"format",WireText("jetlevel")},{"version",WireInt(1)},{"name",WireText("Legacy")},{"dependencies",WireArray({WireText(text)})},{"objects",WireArray({})}});bytes=LevelEnvelope(v1,descriptor,child,key);JET_CHECK(Asset::ValidateCookedPayload({bytes.data(),bytes.size()},descriptor,{},payload));file.payload.id=child;JET_CHECK(!DecodeCookedLevel(payload,catalog,output));
}
JET_TEST("DVAL canonical scalar vectors consume exact bytes and preserve output on failure") {
    const std::uint8_t scalar[]={2,1,0,0,0,0,0,0,0};WorldValue value;
    JET_CHECK(DecodeWorldValue({scalar,sizeof(scalar)},value));std::int64_t number=0;JET_CHECK(value.Integer(number)&&number==1);
    const std::uint8_t invalid[]={1,2};JET_CHECK(!DecodeWorldValue({invalid,sizeof(invalid)},value));JET_CHECK(value.Integer(number)&&number==1);
    const std::uint8_t extra[]={1,0,0};JET_CHECK(!DecodeWorldValue({extra,sizeof(extra)},value));
    const std::uint8_t duplicate[]={6,2,0,0,0,1,0,0,0,'a',1,0,1,0,0,0,'a',1,0};JET_CHECK(!DecodeWorldValue({duplicate,sizeof(duplicate)},value));
    const std::uint8_t utf8[]={4,2,0,0,0,0xc0,0x80};JET_CHECK(!DecodeWorldValue({utf8,sizeof(utf8)},value));
    const std::uint8_t nul[]={4,1,0,0,0,0};JET_CHECK(DecodeWorldValue({nul,sizeof(nul)},value));std::string_view text;JET_CHECK(value.String(text)&&text.size()==1&&text[0]==0);
    const std::uint8_t emptyKey[]={6,1,0,0,0,0,0,0,0,1,0};JET_CHECK(DecodeWorldValue({emptyKey,sizeof(emptyKey)},value));bool boolean=true;JET_CHECK(value.Get("").Boolean(boolean)&&!boolean);
}
JET_TEST("Decoded native and scratch bytes charge the same pool with exact noexcept unwind") {
    alignas(std::max_align_t) std::array<std::uint8_t,1024> bytes{};PlanPool pool({bytes.data(),bytes.size()});int destroyed=0;
    struct Config {int* count;~Config()noexcept{++*count;}};
    {PlanDecodeContext context(pool);Config* config=nullptr;JET_CHECK(context.Create(config,&destroyed));JET_CHECK(pool.UsedBytes()>=sizeof(Config));
      void* output=reinterpret_cast<void*>(1);JET_CHECK(!context.Allocate(2048,alignof(Config),output));JET_CHECK(output==reinterpret_cast<void*>(1));}
    JET_CHECK(destroyed==1&&pool.UsedBytes()==0);
    try{PlanDecodeContext context(pool);Config* config=nullptr;JET_CHECK(context.Create(config,&destroyed));throw std::runtime_error("decode");}catch(...){}
    JET_CHECK(destroyed==2&&pool.UsedBytes()==0);
}
JET_TEST("Registry rejects conflicting persistence descriptors and unknown versions without constructors") {
    WorldTypeRegistry registry;JET_CHECK(registry.RegisterSceneObject());JET_CHECK(registry.RegisterSceneObject());
    JET_CHECK(registry.Find("jet.scene.object",1));JET_CHECK(!registry.Find("jet.scene.object",2));JET_CHECK(!registry.Find("unknown",1));
}
JET_TEST("Public cooked document decoders reject forged views without dereferencing or changing outputs") {
    Asset::CookedPayloadView forged;forged.descriptor.kind=Asset::AssetKind::LevelDocument;forged.chunkCount=2;forged.chunks[0].offset=UINT64_MAX;
    LevelDocument level;level.name[0]='L';Asset::ProjectContentDesc catalog;
    JET_CHECK(!DecodeCookedLevel(forged,catalog,level));JET_CHECK(level.name[0]=='L');
    forged.descriptor.kind=Asset::AssetKind::WorldDocument;WorldDocument world;world.name[0]='W';JET_CHECK(!DecodeCookedWorld(forged,catalog,world));JET_CHECK(world.name[0]=='W');
}
namespace {
struct OnlyConfig {OnlyConfig(int v,int* d)noexcept:value(v),destroyed(d){}int value=0;int* destroyed=nullptr;~OnlyConfig()noexcept{if(destroyed)++*destroyed;}};
int gameplayConstructors=0,configDestructors=0;bool expand=false,throwDecode=false,undeclared=false;
class ConstructorOnly final:public GameFramework::PlayObject {JET_OBJECT_BODY(ConstructorOnly,GameFramework::PlayObject) public:explicit ConstructorOnly(const OnlyConfig&){++gameplayConstructors;}};
JET_OBJECT_IMPL_NO_FACTORY(ConstructorOnly,GameFramework::PlayObject)
Core::RuntimeResult DecodeOnly(WorldValue,PlanDecodeContext& context,const void*& out){OnlyConfig* config=nullptr;auto result=context.Create(config,7,&configDestructors);if(!result)return result;if(throwDecode)throw std::runtime_error("pure decoder");if(expand){void* large=nullptr;result=context.Allocate(4*1024*1024,64,large);if(!result)return result;}out=config;return result;}
Core::RuntimeResult ConfigDeps(WorldValue,const void*,CodecDependencies& out){out={};if(undeclared){out.count=1;out.ids[0].bytes[0]=7;}return Core::RuntimeResult::Success();}
GameFramework::PlayCreateResult MakeOnly(GameFramework::PlayLevel level,const GameFramework::PlaySpawnDesc& spawn,const void* value){return level.Create<ConstructorOnly>(spawn,*static_cast<const OnlyConfig*>(value));}
}
JET_TEST("Real constructor-only codecs preflight without construction and unwind native expansion exceptions and uncovered dependencies") {
    WorldTypeRegistry registry;JET_CHECK(registry.Register({"test.constructor_only",1,&ConstructorOnly::StaticClass(),DecodeOnly,ConfigDeps,MakeOnly}));
    WorldTypeCodec conflict{"test.constructor_only",1,&SceneObject::StaticClass(),DecodeOnly,ConfigDeps,MakeOnly};JET_CHECK(!registry.Register(conflict));
    const std::uint8_t empty[]={6,0,0,0,0};WorldValue data;JET_CHECK(DecodeWorldValue({empty,sizeof(empty)},data));LevelObject object;object.type="test.constructor_only";object.dataVersion=1;object.data=data;LevelDocument level;
    level.initialStreamingCount=1;level.initialStreamingLevels[0].bytes[0]=7;level.semanticVersion=2;
    alignas(std::max_align_t) std::array<std::uint8_t,2048> bytes{};PlanPool pool({bytes.data(),bytes.size()});gameplayConstructors=0;
    for(unsigned mode=0;mode<4;++mode){expand=mode==1;throwDecode=mode==2;undeclared=mode==3;auto destroyed=configDestructors;
        {PlanDecodeContext context(pool);const WorldTypeCodec* codec=nullptr;const void* config=nullptr;auto result=registry.Decode(object,level,context,codec,config);JET_CHECK(bool(result)==(mode==0));if(result)JET_CHECK(static_cast<const OnlyConfig*>(config)->value==7);JET_CHECK(gameplayConstructors==0);}
        // The decoded value is registered and destroyed exactly once.
        JET_CHECK(configDestructors==destroyed+1);JET_CHECK(pool.UsedBytes()==0);
    }
    expand=throwDecode=undeclared=false;
}
