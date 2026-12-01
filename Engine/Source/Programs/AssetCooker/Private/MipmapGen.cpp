#include "MipmapGen.h"

#include "ImportCommon.h"
#include "stb_image.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace JetEngine::AssetCooker {

namespace {

inline constexpr std::uint32_t kMaxCookedMipLevels = 32;

float SrgbByteToLinear(std::uint8_t v) noexcept {
    const float u = static_cast<float>(v) / 255.0f;
    if (u <= 0.04045f) {
        return u / 12.92f;
    }
    return std::pow((u + 0.055f) / 1.055f, 2.4f);
}

std::uint8_t LinearToSrgbByte(float l) noexcept {
    const float clamped = std::clamp(l, 0.0f, 1.0f);
    float s = 0.0f;
    if (clamped <= 0.0031308f) {
        s = clamped * 12.92f;
    } else {
        s = 1.055f * std::pow(clamped, 1.0f / 2.4f) - 0.055f;
    }
    const long rounded = std::lround(std::clamp(s, 0.0f, 1.0f) * 255.0f);
    return static_cast<std::uint8_t>(std::clamp(rounded, 0L, 255L));
}

std::uint8_t LinearToUnormByte(float l) noexcept {
    const long rounded = std::lround(std::clamp(l, 0.0f, 1.0f) * 255.0f);
    return static_cast<std::uint8_t>(std::clamp(rounded, 0L, 255L));
}

} // namespace

Core::RuntimeResult DecodeJetTexToRgba8(const HostAssetFormat::JetTexData& tex,
                                        std::vector<std::uint8_t>& outRgba8) {
    if (const auto r = HostAssetFormat::ValidateJetTex(tex); !r) {
        return r;
    }

    const std::uint64_t expectedBytes =
        static_cast<std::uint64_t>(tex.width) * static_cast<std::uint64_t>(tex.height) * 4ULL;
    if (expectedBytes == 0 || expectedBytes > HostAssetFormat::kMaxJetTexPayloadBytes) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                    "Decoded texture RGBA8 size exceeds limit.");
    }

    if (tex.sourceEncoding == HostAssetFormat::JetTexSourceEncoding::Rgba8) {
        if (tex.payload.size() != expectedBytes) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "RGBA8 .jettex payload byte count mismatch.");
        }
        outRgba8 = tex.payload;
        return Core::RuntimeResult::Success();
    }

    if (tex.payload.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                    "Encoded image payload exceeds decoder limit.");
    }

    int decodedW = 0;
    int decodedH = 0;
    int decodedComp = 0;
    unsigned char* pixels =
        stbi_load_from_memory(tex.payload.data(), static_cast<int>(tex.payload.size()), &decodedW,
                              &decodedH, &decodedComp, 4);
    if (!pixels) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "Failed to decode PNG/JPEG payload in .jettex.");
    }

    const bool dimsMatch = decodedW > 0 && decodedH > 0 &&
                           static_cast<std::uint32_t>(decodedW) == tex.width &&
                           static_cast<std::uint32_t>(decodedH) == tex.height;
    if (!dimsMatch) {
        stbi_image_free(pixels);
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "Decoded .jettex image dimensions do not match header.");
    }

    outRgba8.assign(pixels, pixels + static_cast<std::size_t>(expectedBytes));
    stbi_image_free(pixels);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GenerateMipmapChain(const std::vector<std::uint8_t>& baseRgba8,
                                        std::uint32_t width, std::uint32_t height,
                                        HostAssetFormat::JetTexColorSpace colorSpace,
                                        bool generateMipmaps, std::vector<MipLevel>& outMips) {
    if (width < HostAssetFormat::kMinJetTexDimension ||
        width > HostAssetFormat::kMaxJetTexDimension ||
        height < HostAssetFormat::kMinJetTexDimension ||
        height > HostAssetFormat::kMaxJetTexDimension) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Texture dimensions out of supported range.");
    }

    const std::uint64_t expectedBase =
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) * 4ULL;
    if (baseRgba8.size() != expectedBase) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Base RGBA8 buffer size does not match dimensions.");
    }

    std::vector<MipLevel> mips;
    mips.push_back(MipLevel{width, height, baseRgba8});

    if (!generateMipmaps || (width == 1 && height == 1)) {
        outMips = std::move(mips);
        return Core::RuntimeResult::Success();
    }

    const bool isSrgb = (colorSpace == HostAssetFormat::JetTexColorSpace::Srgb);

    // Maintain linear float RGBA buffer across mip levels to avoid compounding quantization drift.
    std::vector<float> curLinear(static_cast<std::size_t>(expectedBase));
    for (std::size_t i = 0; i < static_cast<std::size_t>(width) * height; ++i) {
        const std::size_t p = i * 4;
        if (isSrgb) {
            curLinear[p + 0] = SrgbByteToLinear(baseRgba8[p + 0]);
            curLinear[p + 1] = SrgbByteToLinear(baseRgba8[p + 1]);
            curLinear[p + 2] = SrgbByteToLinear(baseRgba8[p + 2]);
        } else {
            curLinear[p + 0] = static_cast<float>(baseRgba8[p + 0]) / 255.0f;
            curLinear[p + 1] = static_cast<float>(baseRgba8[p + 1]) / 255.0f;
            curLinear[p + 2] = static_cast<float>(baseRgba8[p + 2]) / 255.0f;
        }
        curLinear[p + 3] = static_cast<float>(baseRgba8[p + 3]) / 255.0f;
    }

    std::uint32_t curW = width;
    std::uint32_t curH = height;

    while ((curW > 1 || curH > 1) && mips.size() < kMaxCookedMipLevels) {
        const std::uint32_t nextW = std::max(curW >> 1, 1u);
        const std::uint32_t nextH = std::max(curH >> 1, 1u);
        const std::size_t nextPixels = static_cast<std::size_t>(nextW) * nextH;

        std::vector<float> nextLinear(nextPixels * 4);
        MipLevel nextLevel{};
        nextLevel.width = nextW;
        nextLevel.height = nextH;
        nextLevel.rgba8.resize(nextPixels * 4);

        for (std::uint32_t y = 0; y < nextH; ++y) {
            const std::uint32_t sy0 = std::min(y * 2, curH - 1);
            const std::uint32_t sy1 = std::min(y * 2 + 1, curH - 1);
            for (std::uint32_t x = 0; x < nextW; ++x) {
                const std::uint32_t sx0 = std::min(x * 2, curW - 1);
                const std::uint32_t sx1 = std::min(x * 2 + 1, curW - 1);

                const std::size_t i00 = (static_cast<std::size_t>(sy0) * curW + sx0) * 4;
                const std::size_t i10 = (static_cast<std::size_t>(sy0) * curW + sx1) * 4;
                const std::size_t i01 = (static_cast<std::size_t>(sy1) * curW + sx0) * 4;
                const std::size_t i11 = (static_cast<std::size_t>(sy1) * curW + sx1) * 4;

                const std::size_t dst = (static_cast<std::size_t>(y) * nextW + x) * 4;
                for (std::size_t c = 0; c < 4; ++c) {
                    nextLinear[dst + c] = 0.25f * (curLinear[i00 + c] + curLinear[i10 + c] +
                                                   curLinear[i01 + c] + curLinear[i11 + c]);
                }

                if (isSrgb) {
                    nextLevel.rgba8[dst + 0] = LinearToSrgbByte(nextLinear[dst + 0]);
                    nextLevel.rgba8[dst + 1] = LinearToSrgbByte(nextLinear[dst + 1]);
                    nextLevel.rgba8[dst + 2] = LinearToSrgbByte(nextLinear[dst + 2]);
                } else {
                    nextLevel.rgba8[dst + 0] = LinearToUnormByte(nextLinear[dst + 0]);
                    nextLevel.rgba8[dst + 1] = LinearToUnormByte(nextLinear[dst + 1]);
                    nextLevel.rgba8[dst + 2] = LinearToUnormByte(nextLinear[dst + 2]);
                }
                nextLevel.rgba8[dst + 3] = LinearToUnormByte(nextLinear[dst + 3]);
            }
        }

        mips.push_back(std::move(nextLevel));
        curLinear = std::move(nextLinear);
        curW = nextW;
        curH = nextH;
    }

    outMips = std::move(mips);
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::AssetCooker
