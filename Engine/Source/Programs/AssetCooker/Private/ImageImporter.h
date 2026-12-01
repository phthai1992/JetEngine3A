#pragma once

#include "AssetId.h"
#include "ImportCommon.h"
#include "JetTexCodec.h"
#include "RuntimeResult.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace JetEngine::AssetCooker {

[[nodiscard]] bool IsSupportedImageExtension(const std::filesystem::path& path);

[[nodiscard]] Core::RuntimeResult
ProbeAndValidateImageBytes(const std::vector<std::uint8_t>& bytes, std::uint32_t& outWidth,
                           std::uint32_t& outHeight,
                           HostAssetFormat::JetTexSourceEncoding& outEncoding);

struct BuildJetTexParams final {
    Asset::AssetId assetId{}; // if invalid, a new UUIDv4 will be generated
    HostAssetFormat::JetTexColorSpace colorSpace = HostAssetFormat::JetTexColorSpace::Srgb;
    bool generateMipmaps = true;
    HostAssetFormat::JetTexFilterMode filterMode =
        HostAssetFormat::JetTexFilterMode::LinearMipmapLinear;
    HostAssetFormat::JetTexWrapMode wrapS = HostAssetFormat::JetTexWrapMode::Repeat;
    HostAssetFormat::JetTexWrapMode wrapT = HostAssetFormat::JetTexWrapMode::Repeat;
    std::string importSource;
};

[[nodiscard]] Core::RuntimeResult
BuildJetTexFromImageBytes(const std::vector<std::uint8_t>& imageBytes,
                          const BuildJetTexParams& params, HostAssetFormat::JetTexData& outTex,
                          std::vector<std::uint8_t>& outEncodedBytes);

[[nodiscard]] Core::RuntimeResult ImportStandaloneImage(const ImportOptions& options,
                                                        ImportReport& outReport);

} // namespace JetEngine::AssetCooker
