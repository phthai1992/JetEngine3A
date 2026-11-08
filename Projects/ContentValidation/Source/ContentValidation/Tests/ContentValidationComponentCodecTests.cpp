#include "../Private/ContentValidationComponents.h"
#include "WorldTypeRegistry.h"
#include "TestFramework.h"
#include <vector>
#include <cstring>
namespace JetEngine::ContentValidation {
Core::RuntimeResult RegisterContentValidationContentTypes(SceneFramework::WorldTypeRegistry&);
JET_TEST("ContentValidation real component codec validates pure bounded configuration and matching metadata") {
    SceneFramework::WorldTypeRegistry registry;JET_CHECK(RegisterContentValidationContentTypes(registry));
    auto* codec=registry.FindComponent("validation.lifetime",1);JET_CHECK(codec&&codec->type==&ValidationLifetimeComponent::StaticClass()&&registry.FindComponent("jet.camera",1));
    auto storage=std::make_unique<std::uint8_t[]>(64*1024);SceneFramework::PlanPool pool({storage.get(),64*1024});
    for(double number:{0.0,0.25,60.0,60.001}){
        // Canonical single-field DVAL table. Custom numeric values are decoded
        // by the real project descriptor; no construct callback is invoked.
        std::vector<std::uint8_t> data{6};auto u32=[&](unsigned n){for(unsigned i=0;i<4;++i)data.push_back(static_cast<std::uint8_t>(n>>(8*i)));};
        u32(1);const std::string field="seconds";u32(static_cast<unsigned>(field.size()));data.insert(data.end(),field.begin(),field.end());
        data.push_back(3);std::uint64_t bits=0;std::memcpy(&bits,&number,8);
        for(unsigned i=0;i<8;++i)data.push_back(static_cast<std::uint8_t>(bits>>(8*i)));
        SceneFramework::WorldValue value;JET_CHECK(SceneFramework::DecodeWorldValue({data.data(),data.size()},value));SceneFramework::LevelComponent source;source.key="custom";source.type="validation.lifetime";source.dataVersion=1;source.data=value;SceneFramework::LevelDocument level;
        {SceneFramework::PlanDecodeContext context(pool);const SceneFramework::ComponentTypeCodec* found=nullptr;const void* config=nullptr;auto r=registry.Decode(source,level,context,found,config);const bool valid=number>=0.25&&number<=60;JET_CHECK(bool(r)==valid);if(valid)JET_CHECK(found==codec&&*static_cast<const float*>(config)==static_cast<float>(number));source.hasScene=true;JET_CHECK(!registry.Decode(source,level,context,found,config));}
        JET_CHECK(pool.UsedBytes()==0);
    }
}
}
