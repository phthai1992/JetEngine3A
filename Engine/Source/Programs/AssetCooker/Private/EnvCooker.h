#pragma once

#include "AssetId.h"
#include "JetEnvCodec.h"
#include "RuntimeResult.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace JetEngine::AssetCooker {

struct EnvCookOptions final {
    std::string platform = "Windows"; // "Windows" or "Android"
    std::string profile;              // optional: "Desktop" or "Mobile" (empty derives from platform)
    std::filesystem::path cmgenPath;  // Optional override; auto-discovered if empty
    std::uint32_t iblSamples = 1024;
    std::uint32_t iblSizeOverride = 0;    // 0 = use JetEnvData per-platform size
    std::uint32_t skyboxSizeOverride = 0; // 0 = use JetEnvData per-platform size
};

struct CookedEnvironmentOutput final {
    Asset::AssetId id{};
    Asset::ContentKey key{};
    Asset::ContentKey digest{};
    std::uint64_t byteSize = 0;
    std::uint32_t iblSize = 0;
    std::uint32_t iblMipCount = 0;
    std::uint32_t skyboxSize = 0;
    std::vector<std::uint8_t> bytes;
};

[[nodiscard]] std::filesystem::path
DiscoverCmgenExecutable(const std::filesystem::path& startDir = {});

[[nodiscard]] Core::RuntimeResult CookEnvironmentData(const HostAssetFormat::JetEnvData& env,
                                                      const EnvCookOptions& options,
                                                      CookedEnvironmentOutput& outCooked);

[[nodiscard]] Core::RuntimeResult CookEnvironmentFileToJec(
    const std::filesystem::path& jetEnvPath, const std::filesystem::path& outputJecPath,
    const EnvCookOptions& options, CookedEnvironmentOutput& outCooked);

} // namespace JetEngine::AssetCooker
