#pragma once
#include "WorldValue.h"
#include <filesystem>
#include <string>
#include <vector>
namespace JetEngine::SceneFramework::Host {
struct StartupConfig {std::string gameDefaultWorld,editorStartupWorld;};
bool PortableSourcePath(std::string_view)noexcept;
Core::RuntimeResult ParseStartupConfig(std::string_view,StartupConfig&);
Core::RuntimeResult ReadText(const std::filesystem::path&,std::string&);
Core::RuntimeResult CheckedPath(const std::filesystem::path& root,std::string_view relative,std::filesystem::path& out,bool contentOnly=true);
Core::RuntimeResult ReadIdentity(const std::filesystem::path&,std::string_view,Asset::AssetKind,Asset::AssetId&);
struct SourceEntry {std::string path;Asset::AssetId id{};Asset::AssetKind kind=Asset::AssetKind::LevelDocument;};
Core::RuntimeResult ScanSources(const std::filesystem::path&,std::vector<SourceEntry>&);
// Reads just the data-only top-level literal roots array, including comments
// and escaped quoted strings; no PowerShell execution. Range is its value span.
Core::RuntimeResult ParseAdditionalWorldRoots(std::string_view,std::vector<std::string>&,std::size_t& begin,std::size_t& length);
}
