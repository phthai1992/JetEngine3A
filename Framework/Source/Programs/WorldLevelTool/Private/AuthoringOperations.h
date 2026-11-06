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
struct MigrationMapping {std::string source,destination;};
// Host-only structural planning; no project codec dependency or source writes.
Core::RuntimeResult PlanMigration(const std::filesystem::path&,const std::vector<MigrationMapping>&,bool project,std::string& json);
Core::RuntimeResult ReadMigrationMapping(std::string_view,std::vector<MigrationMapping>&);
Core::RuntimeResult SaveMigrationPlan(const std::filesystem::path& root,const std::filesystem::path& output,std::string_view);
// Apply requires independently checked staged bytes. stopAfter is a deterministic
// host-test interruption seat; ordinary CLI callers retain the unlimited default.
Core::RuntimeResult ApplyMigration(const std::filesystem::path&,std::string_view plan,std::string_view validation,const std::filesystem::path& journal,std::size_t stopAfter=SIZE_MAX);
Core::RuntimeResult RecoverMigration(const std::filesystem::path&,const std::filesystem::path& journal,bool rollback);
}
