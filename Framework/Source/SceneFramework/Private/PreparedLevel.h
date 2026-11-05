#pragma once
#include "WorldTypeRegistry.h"
namespace JetEngine::SceneFramework::Detail {
class PreparedLevel final {
public:
    explicit PreparedLevel(PlanPool& pool):storage_(pool){}
    Core::RuntimeResult Decode(const Asset::CookedPayloadView&,const Asset::ProjectContentDesc&,const WorldTypeRegistry&);
    Core::RuntimeResult Populate(GameFramework::PlayLevel,Asset::AssetId viewpoint,GameFramework::PlayObjectRef&);
    std::uint32_t ObjectCount()const noexcept{return level_.objects.Size();}
    Core::RuntimeResult ValidateAdmission(const GameFramework::PlayLimits&,std::size_t& aggregate)const;
    Core::RuntimeResult ValidateViewpoint(Asset::AssetId)const;
    const LevelDocument& Document()const noexcept{return level_;}
private:
    struct Object {LevelObject source{};const WorldTypeCodec* codec=nullptr;const void* config=nullptr;};
    PlanDecodeContext storage_;LevelDocument level_{};Object* objects_=nullptr;
};
}
