#pragma once
#include "AssetId.h"
namespace JetEngine::RenderCore {
// Immutable content identities in extraction records, never World/backend
// pointers. The current demand scope owns residency, not the value itself.
struct RenderContent final {
    Asset::AssetId mesh{},material{};
    bool IsValid()const noexcept{return mesh.IsValid()&&material.IsValid();}
};
}
