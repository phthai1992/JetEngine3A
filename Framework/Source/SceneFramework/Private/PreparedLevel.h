#pragma once
#include "WorldTypeRegistry.h"
namespace JetEngine::SceneFramework::Detail {
class PreparedLevel final {
public:
    explicit PreparedLevel(PlanPool& pool):storage_(pool){}
    Core::RuntimeResult Decode(const Asset::CookedPayloadView&,const Asset::ProjectContentDesc&,const WorldTypeRegistry&);
    Core::RuntimeResult Populate(GameFramework::PlayLevel,Asset::AssetId viewpoint,GameFramework::PlayObjectRef&);
    Core::RuntimeResult ComposeObject(GameFramework::PlayLevel,GameFramework::PlayObjectRef,GameFramework::ComponentBuilder&);
    GameFramework::CompositionRequirements Requirements()const noexcept{return requirements_;}
    std::uint32_t ObjectCount()const noexcept{return level_.objects.Size();}
    Core::RuntimeResult ValidateAdmission(const GameFramework::PlayLimits&,std::size_t& aggregate)const;
    Core::RuntimeResult ValidateViewpoint(Asset::AssetId)const;
    const LevelDocument& Document()const noexcept{return level_;}
private:
    struct Component {LevelComponent source{};const ComponentTypeCodec* codec=nullptr;const void* config=nullptr;GameFramework::PlayComponentRef created{};std::uint32_t parent=UINT32_MAX;};
    struct Object {LevelObject source{};const WorldTypeCodec* codec=nullptr;const void* config=nullptr;Component* components=nullptr;GameFramework::PlayObjectRef created{};GameFramework::PlayLevelRef level{};bool composed=false;};
    PlanDecodeContext storage_;LevelDocument level_{};Object* objects_=nullptr;
    GameFramework::CompositionRequirements requirements_{};
};
}
