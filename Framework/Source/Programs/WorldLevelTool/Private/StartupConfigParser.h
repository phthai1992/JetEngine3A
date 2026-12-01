#pragma once
#include "WorldValue.h"
#include <filesystem>
#include <string>
#include <vector>
namespace JetEngine::SceneFramework::Host {
struct StartupConfig {
    bool levelRoot = false;
    std::string gameDefaultWorld, editorStartupWorld, gameDefaultLevel, editorStartupLevel;
    const std::string& GamePath() const noexcept {
        return levelRoot ? gameDefaultLevel : gameDefaultWorld;
    }
    const std::string& EditorPath() const noexcept {
        return levelRoot ? editorStartupLevel : editorStartupWorld;
    }
    Asset::AssetKind RootKind() const noexcept {
        return levelRoot ? Asset::AssetKind::LevelDocument : Asset::AssetKind::WorldDocument;
    }
};
bool PortableSourcePath(std::string_view) noexcept;
bool AssetKindFromPath(std::string_view path, Asset::AssetKind& outKind) noexcept;
bool IsRawAssetExtension(std::string_view ext) noexcept;
Core::RuntimeResult ParseStartupConfig(std::string_view, StartupConfig&);
Core::RuntimeResult ReadText(const std::filesystem::path&, std::string&);
Core::RuntimeResult CheckedPath(const std::filesystem::path& root, std::string_view relative,
                                std::filesystem::path& out, bool contentOnly = true);
Core::RuntimeResult ReadIdentity(const std::filesystem::path&, std::string_view, Asset::AssetKind,
                                 Asset::AssetId&);
Core::RuntimeResult ReadAnyIdentity(const std::filesystem::path&, std::string_view,
                                    Asset::AssetKind&, Asset::AssetId&);
struct SourceEntry {
    std::string path;
    Asset::AssetId id{};
    Asset::AssetKind kind = Asset::AssetKind::LevelDocument;
};
Core::RuntimeResult ScanSources(const std::filesystem::path&, std::vector<SourceEntry>&,
                                std::vector<std::string>* warnings = nullptr);
// Reads just the data-only top-level literal roots array, including comments
// and escaped quoted strings; no PowerShell execution. Range is its value span.
Core::RuntimeResult ParseAdditionalWorldRoots(std::string_view, std::vector<std::string>&,
                                              std::size_t& begin, std::size_t& length);
Core::RuntimeResult ParseAdditionalLevelRoots(std::string_view, std::vector<std::string>&,
                                              std::size_t& begin, std::size_t& length);
Core::RuntimeResult ParseNamedLevelRoots(std::string_view, std::string_view key,
                                         std::vector<std::string>&, std::size_t& begin,
                                         std::size_t& length);
Core::RuntimeResult ParseProjectRoots(std::string_view, bool levelRoot, std::vector<std::string>&);
Core::RuntimeResult ConvertProjectRoots(std::string_view, const std::vector<std::string>& levels,
                                        std::string&);
}
