#pragma once
#include "WorldDocument.h"
#include "LevelDocument.h"
#include <functional>
#include <string>
#include <vector>
namespace JetEngine::SceneFramework::Host {
using ResolveSource=std::function<Core::RuntimeResult(std::string_view,Asset::AssetId&)>;
struct SourceDocument {Asset::AssetKind kind=Asset::AssetKind::LevelDocument;std::vector<std::uint8_t> body;std::string canonical;};
Core::RuntimeResult ParseSource(std::string_view,Asset::AssetKind,const ResolveSource&,SourceDocument&);
Core::RuntimeResult ParseSidecar(std::string_view,Asset::AssetKind,Asset::AssetId&);
}
