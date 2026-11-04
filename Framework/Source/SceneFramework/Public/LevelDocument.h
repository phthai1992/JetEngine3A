#pragma once
#include "WorldValue.h"
#include "ProjectContent.h"
#include "PlayTypes.h"
#include <array>
namespace JetEngine::SceneFramework {
struct LevelObject final {
    Asset::AssetId localId{};std::string_view type{},name{};std::uint32_t dataVersion=0;
    GameFramework::PlaySpawnDesc spawn{};WorldValue data{};
};
// Data and object view borrow the validated canonical body, owned by a plan.
struct LevelDocument final {
    std::array<char,129> name{};std::uint32_t nameBytes=0;WorldValue objects{};
    std::array<Asset::AssetId,64> dependencies{};std::uint32_t dependencyCount=0;
};
Core::RuntimeResult DecodeLevelObject(WorldValue,LevelObject&);
Core::RuntimeResult DecodeLevelDocument(WorldValue,LevelDocument&);
Core::RuntimeResult DecodeCookedLevel(const Asset::CookedPayloadView&,const Asset::ProjectContentDesc&,LevelDocument&);
}
