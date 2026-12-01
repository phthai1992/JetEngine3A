#pragma once

#include "AssetId.h"
#include "RuntimeResult.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace JetEngine::AssetCooker {

struct ImportOptions final {
    std::filesystem::path sourcePath;
    std::string destContentDir; // e.g. "Content/Models" or "Content"
    std::filesystem::path projectRoot;
    bool createSubfolders = false;
    bool overwrite = false;
};

struct ImportReport final {
    std::string
        primaryAssetPath; // Content-relative path of primary output (.jetmodel, .jetmesh, or .jettex)
    std::vector<std::string> emittedAssets; // Content-relative paths
    std::vector<std::string> warnings;
};

struct ReimportOptions final {
    std::string assetContentPath; // Content-relative path to .jettex, .jetmesh, or .jetmodel
    std::filesystem::path projectRoot;
    std::filesystem::path sourceOverride; // optional
    bool updateModel = false;
};

struct ReimportReport final {
    std::vector<std::string> updatedAssets; // Content-relative paths
    std::vector<std::string> createdAssets; // Content-relative paths (e.g. new material slots)
    std::vector<std::string> warnings;
};

[[nodiscard]] Core::RuntimeResult Fail(Core::RuntimeResultCode code, std::string_view message);

[[nodiscard]] Asset::AssetId GenerateAssetId();

[[nodiscard]] std::string SanitizeAsciiName(std::string_view raw, std::string_view fallback,
                                            std::size_t maxLen = 64);

[[nodiscard]] std::string NormalizeSlashes(std::string_view path);

[[nodiscard]] std::string ToLowerAscii(std::string_view text);

[[nodiscard]] Core::RuntimeResult NormalizeContentDir(std::string_view rawDest,
                                                      std::string& outContentDir);

[[nodiscard]] Core::RuntimeResult NormalizeContentAssetPath(std::string_view rawPath,
                                                            std::string& outContentPath);

[[nodiscard]] std::string JoinContentPath(std::string_view dir, std::string_view filename);

[[nodiscard]] Core::RuntimeResult MakeImportSourceString(const std::filesystem::path& sourcePath,
                                                         const std::filesystem::path& projectRoot,
                                                         std::string& outImportSource);

[[nodiscard]] std::filesystem::path
ResolveImportSourcePath(std::string_view importSource, const std::filesystem::path& projectRoot);

[[nodiscard]] Core::RuntimeResult ReadFileBytes(const std::filesystem::path& path,
                                                std::vector<std::uint8_t>& outBytes);
[[nodiscard]] Core::RuntimeResult WriteFileBytes(const std::filesystem::path& path,
                                                 const std::vector<std::uint8_t>& bytes);
[[nodiscard]] Core::RuntimeResult WriteFileBytesAtomic(const std::filesystem::path& path,
                                                       const std::vector<std::uint8_t>& bytes);
[[nodiscard]] Core::RuntimeResult ReadFileText(const std::filesystem::path& path,
                                               std::string& outText);
[[nodiscard]] Core::RuntimeResult WriteFileText(const std::filesystem::path& path,
                                                std::string_view text);

[[nodiscard]] Core::RuntimeResult CheckOutputCollision(const std::filesystem::path& fullPath,
                                                       std::string_view contentPath,
                                                       bool overwrite);

[[nodiscard]] std::string FormatTomlFloat(float value);
[[nodiscard]] std::string FormatTomlString(std::string_view value);

} // namespace JetEngine::AssetCooker
