#pragma once

#include "RuntimeResult.h"

#include <cstddef>
#include <filesystem>
#include <string>

namespace JetEngine::AssetCooker {

struct CookContentOptions final {
    std::filesystem::path projectRoot;
    std::string platform; // "Windows" or "Android"
    std::string profile;  // optional: "Desktop" or "Mobile" (empty derives from platform)
    std::filesystem::path materialRoot;
    std::filesystem::path shaderRoot; // optional
    std::filesystem::path cmgenPath;  // optional override for cmgen.exe
    std::filesystem::path outputDir;
};

struct CookContentReport final {
    std::size_t cookedTextures = 0;
    std::size_t cookedMaterials = 0;
    std::size_t cookedMeshes = 0;
    std::size_t cookedEnvironments = 0;
    std::filesystem::path manifestPath;
};

class AssetCookerRegistry;

[[nodiscard]] Core::RuntimeResult CookProjectContent(const CookContentOptions& options,
                                                     CookContentReport& outReport);

[[nodiscard]] Core::RuntimeResult CookProjectContent(const CookContentOptions& options,
                                                     const AssetCookerRegistry& registry,
                                                     CookContentReport& outReport);

} // namespace JetEngine::AssetCooker
