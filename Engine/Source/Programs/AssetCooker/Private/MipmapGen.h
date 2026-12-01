#pragma once

#include "JetTexCodec.h"
#include "RuntimeResult.h"

#include <cstdint>
#include <vector>

namespace JetEngine::AssetCooker {

struct MipLevel final {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba8;
};

// Decodes a validated JetTexData payload (PNG, JPEG, or raw RGBA8) into tightly packed RGBA8 pixels.
[[nodiscard]] Core::RuntimeResult DecodeJetTexToRgba8(const HostAssetFormat::JetTexData& tex,
                                                      std::vector<std::uint8_t>& outRgba8);

// Generates a box-filter mipmap chain (1..32 levels when generateMipmaps is true, 1 level when false).
// When colorSpace == Srgb, RGB channels are converted to linear space before filtering and back to sRGB;
// alpha is always filtered linearly.
[[nodiscard]] Core::RuntimeResult GenerateMipmapChain(const std::vector<std::uint8_t>& baseRgba8,
                                                      std::uint32_t width, std::uint32_t height,
                                                      HostAssetFormat::JetTexColorSpace colorSpace,
                                                      bool generateMipmaps,
                                                      std::vector<MipLevel>& outMips);

} // namespace JetEngine::AssetCooker
