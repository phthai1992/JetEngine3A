#pragma once
#include "AuthoringOperations.h"
#include <filesystem>
#include <string>
#include <string_view>

namespace toml {
inline namespace v3 {
class table;
}
} // namespace toml

namespace JetEngine::SceneFramework::Host::Detail {

Asset::AssetKind DocKind(std::string_view path);
bool IsDocumentExtension(std::string_view p);
Asset::AssetId NewId();
std::string FoldLower(std::string_view s);
bool HasFoldedSourceCollision(const std::filesystem::path& root, std::string_view relative);
std::string Format(const toml::table& table);
ResolveSource MakeProjectResolver(const std::filesystem::path& root);
Core::RuntimeResult WriteDocument(const std::filesystem::path& root, std::string_view relative,
                                  std::string_view source);

} // namespace JetEngine::SceneFramework::Host::Detail
