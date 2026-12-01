#pragma once
#include "WorldValue.h"
#include "PlanDecodeContext.h"
#include "ComponentBuilder.h"
#include <array>
namespace JetEngine::SceneFramework {
struct CodecDependencies final {
    std::array<Asset::AssetId, 64> ids{};
    std::uint32_t count = 0;
};
// Copied descriptor; key is copied by the registry. Functions/ClassInfo borrow
// process-lifetime code. Pure decode/dependencies have no gameplay authority.
// Construct copies its call-borrowed config and admits exactly one fresh member.
struct ComponentTypeCodec final {
    const char* key = nullptr;
    std::uint32_t version = 0;
    const ObjectRuntime::ClassInfo* type = nullptr;
    Core::RuntimeResult (*decode)(WorldValue, PlanDecodeContext&, const void*&) = nullptr;
    Core::RuntimeResult (*dependencies)(WorldValue, const void*, CodecDependencies&) = nullptr;
    GameFramework::PlayComponentCreateResult (*construct)(GameFramework::ComponentBuilder&,
                                                          const GameFramework::ComponentSpawnDesc&,
                                                          const void*) = nullptr;
};
}
