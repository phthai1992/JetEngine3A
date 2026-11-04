#pragma once
#include "SourceDocumentParser.h"
#include "StartupConfigParser.h"
namespace JetEngine::SceneFramework::Host {
Core::RuntimeResult WriteChanged(const std::filesystem::path&,std::string_view,bool noOverwrite=false);
Core::RuntimeResult NewLevel(const std::filesystem::path&,std::string_view path,std::string_view name);
Core::RuntimeResult CreateStarter(const std::filesystem::path&,Asset::AssetId mesh,Asset::AssetId material);
Core::RuntimeResult Canonicalize(const std::filesystem::path&,std::string_view path);
Core::RuntimeResult Duplicate(const std::filesystem::path&,std::string_view source,std::string_view destination);
Core::RuntimeResult Move(const std::filesystem::path&,std::string_view source,std::string_view destination);
Core::RuntimeResult ValidateProject(const std::filesystem::path&,std::vector<SourceEntry>* entries=nullptr,StartupConfig* config=nullptr);
Core::RuntimeResult ReadSource(const std::filesystem::path&,std::string_view path,SourceDocument&);
}
