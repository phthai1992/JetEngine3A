#pragma once
#include "WorldValue.h"
#include "ProjectContent.h"
#include <array>
namespace JetEngine::SceneFramework {
struct WorldLevelSlot final {
    std::array<char, 65> key{};
    Asset::AssetId asset{};
    bool initial = false;
};
struct WorldViewpoint final {
    bool present = false;
    std::uint32_t slot = 0;
    Asset::AssetId object{};
    float verticalFovRadians = 1, nearPlane = .1f, farPlane = 1000;
    float exposureEv100 = 13.5f;
};
struct WorldDocument final {
    std::array<char, 129> name{};
    std::uint32_t nameBytes = 0;
    std::array<WorldLevelSlot, 16> levels{};
    std::uint32_t count = 0;
    WorldViewpoint viewpoint{};
};
Core::RuntimeResult DecodeWorldDocument(WorldValue, WorldDocument&);
Core::RuntimeResult DecodeCookedWorld(const Asset::CookedPayloadView&,
                                      const Asset::ProjectContentDesc&, WorldDocument&);
}
