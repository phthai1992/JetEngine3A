#pragma once
#include "WorldDocument.h"
#include "LevelDocument.h"
#include <functional>
#include <string>
#include <vector>
namespace JetEngine::SceneFramework::Host {
using ResolveSource = std::function<Core::RuntimeResult(std::string_view, Asset::AssetId&)>;
struct SourceDocument {
    Asset::AssetKind kind = Asset::AssetKind::LevelDocument;
    Asset::AssetId assetId{};
    std::vector<std::uint8_t> body;
    std::string canonical;
};
Core::RuntimeResult ParseSource(std::string_view, Asset::AssetKind, const ResolveSource&,
                                SourceDocument&);
Core::RuntimeResult ParseEmbeddedAssetId(std::string_view tomlText, Asset::AssetKind expectedKind,
                                         Asset::AssetId& outId);
}
