#pragma once

#include "AssetId.h"
#include "CookedPayload.h"
#include "RuntimeResult.h"

#include <cstdint>
#include <string>
#include <vector>

namespace JetEngine::HostAssetFormat {

inline constexpr char kJetEnvMagic[8] = {'J', 'E', 'T', 'E', 'N', 'V', '0', '1'};
inline constexpr std::uint32_t kJetEnvVersion = 1;
inline constexpr std::uint32_t kJetEnvMinIblSize = 16;
inline constexpr std::uint32_t kJetEnvMaxIblSize = 1024;
inline constexpr std::uint32_t kJetEnvMinSkyboxSize = 16;
inline constexpr std::uint32_t kJetEnvMaxSkyboxSize = 4096;
inline constexpr std::uint64_t kMaxJetEnvPayloadBytes = 128ULL * 1024ULL * 1024ULL;
inline constexpr std::uint32_t kMaxJetEnvImportSourceBytes = 1024;

enum class JetEnvSourceEncoding : std::uint32_t {
    Hdr = 1,
    Exr = 2
};

struct JetEnvData final {
    Asset::AssetId assetId{};
    JetEnvSourceEncoding sourceEncoding = JetEnvSourceEncoding::Hdr;
    std::uint32_t iblSizeDesktop = 128;
    std::uint32_t iblSizeMobile = 128;
    std::uint32_t skyboxSizeDesktop = 1024;
    std::uint32_t skyboxSizeMobile = 512;
    float defaultIntensityLux = 30000.0F;
    std::string importSource;
    std::vector<std::uint8_t> sourceBytes;
};

[[nodiscard]] Core::RuntimeResult ValidateJetEnv(const JetEnvData& env);
[[nodiscard]] Core::RuntimeResult EncodeJetEnv(const JetEnvData& env,
                                               std::vector<std::uint8_t>& outBytes);
[[nodiscard]] Core::RuntimeResult DecodeJetEnv(Asset::ByteView bytes, JetEnvData& outEnv);

} // namespace JetEngine::HostAssetFormat
