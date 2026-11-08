#pragma once
#include "WorldValue.h"
#include "ProjectContent.h"
#include "PlayTypes.h"
#include <array>
namespace JetEngine::SceneFramework {
struct LevelComponent final {
    std::string_view key{},type{},parent="@root";
    std::uint32_t dataVersion=0;bool updateEnabled=false,hasScene=false;
    Math::Transform local=Math::Transform::identity();WorldValue data{};
};
struct LevelObject final {
    Asset::AssetId localId{};std::string_view type{},name{};std::uint32_t dataVersion=0;
    GameFramework::PlaySpawnDesc spawn{};WorldValue data{},components{};
};
// Data and object view borrow the validated canonical body, owned by a plan.
struct LevelDocument final {
    std::array<char,129> name{};std::uint32_t nameBytes=0;WorldValue objects{};
    std::uint32_t semanticVersion=1;
    // Population dependencies only. Opening references never become resident demands.
    std::array<Asset::AssetId,64> dependencies{};std::uint32_t dependencyCount=0;
    std::array<Asset::AssetId,3> initialStreamingLevels{};std::uint32_t initialStreamingCount=0;
    struct Viewpoint final {bool present=false;Asset::AssetId object{};std::string_view component{};float verticalFovRadians=0,nearPlane=0,farPlane=0;} viewpoint{};
};
Core::RuntimeResult DecodeLevelComponent(WorldValue,LevelComponent&);
Core::RuntimeResult DecodeLevelObject(WorldValue,LevelObject&,std::uint32_t semanticVersion=1);
Core::RuntimeResult DecodeLevelDocument(WorldValue,LevelDocument&);
Core::RuntimeResult DecodeCookedLevel(const Asset::CookedPayloadView&,const Asset::ProjectContentDesc&,LevelDocument&);
}
