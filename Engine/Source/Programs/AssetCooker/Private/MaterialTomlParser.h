#pragma once

#include "AssetId.h"
#include "JetMaterialFormat.h"
#include "RuntimeResult.h"

#include <string>
#include <string_view>
#include <vector>

namespace JetEngine::AssetCooker {

struct ParsedModelMeta final {
    Asset::AssetId assetId{};
    std::string name;
    std::vector<std::string>
        meshPaths; // unique Content/.../*.jetmesh paths referenced by [[nodes]]
};

[[nodiscard]] Core::RuntimeResult ParseJetMaterialToml(std::string_view tomlText,
                                                       HostAssetFormat::JetMaterialDesc& outDesc);

[[nodiscard]] Core::RuntimeResult ParseJetModelMeta(std::string_view tomlText,
                                                    ParsedModelMeta& outMeta);

} // namespace JetEngine::AssetCooker
