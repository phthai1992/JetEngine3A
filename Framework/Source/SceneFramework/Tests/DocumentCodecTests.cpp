#include "WorldValue.h"
#include "WorldTypeRegistry.h"
#include "WorldDocument.h"
#include "TestFramework.h"
#include <array>
#include <stdexcept>
using namespace JetEngine;
using namespace JetEngine::SceneFramework;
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
    alignas(std::max_align_t) std::array<std::uint8_t,2048> bytes{};PlanPool pool({bytes.data(),bytes.size()});gameplayConstructors=0;
    for(unsigned mode=0;mode<4;++mode){expand=mode==1;throwDecode=mode==2;undeclared=mode==3;auto destroyed=configDestructors;
        {PlanDecodeContext context(pool);const WorldTypeCodec* codec=nullptr;const void* config=nullptr;auto result=registry.Decode(object,level,context,codec,config);JET_CHECK(bool(result)==(mode==0));if(result)JET_CHECK(static_cast<const OnlyConfig*>(config)->value==7);JET_CHECK(gameplayConstructors==0);}
        // The decoded value is registered and destroyed exactly once.
        JET_CHECK(configDestructors==destroyed+1);JET_CHECK(pool.UsedBytes()==0);
    }
    expand=throwDecode=undeclared=false;
}
