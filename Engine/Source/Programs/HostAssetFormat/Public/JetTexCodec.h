#pragma once

#include "AssetId.h"
#include "CookedPayload.h"
#include "HostAssetPaths.h"
#include "RuntimeResult.h"

#include <cstdint>
#include <string>
#include <vector>

namespace JetEngine::HostAssetFormat {

inline constexpr char kJetTexMagic[8] = {'J', 'E', 'T', 'T', 'E', 'X', '0', '1'};
inline constexpr std::uint32_t kJetTexVersion = 1;
inline constexpr std::uint32_t kMinJetTexDimension = 1;
inline constexpr std::uint32_t kMaxJetTexDimension = 16384;
inline constexpr std::uint32_t kMaxJetTexPayloadBytes = 1024u * 1024u * 1024u;
inline constexpr std::size_t kMaxJetTexHeaderBytes = 50u + kMaxImportSourceBytes;

enum class JetTexColorSpace : std::uint8_t {
    Linear = 0,
    Srgb = 1,
};

enum class JetTexFilterMode : std::uint8_t {
    Linear = 0,
    Nearest = 1,
    LinearMipmapLinear = 2,
    NearestMipmapNearest = 3,
    LinearMipmapNearest = 4,
    NearestMipmapLinear = 5,
};

enum class JetTexWrapMode : std::uint8_t {
    Repeat = 0,
    ClampToEdge = 1,
    MirroredRepeat = 2,
};

enum class JetTexSourceEncoding : std::uint8_t {
    Png = 1,
    Jpeg = 2,
    Rgba8 = 3,
};

struct JetTexData final {
    Asset::AssetId assetId{};
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    JetTexColorSpace colorSpace = JetTexColorSpace::Srgb;
    bool generateMipmaps = true;
    JetTexFilterMode filterMode = JetTexFilterMode::LinearMipmapLinear;
    JetTexWrapMode wrapS = JetTexWrapMode::Repeat;
    JetTexWrapMode wrapT = JetTexWrapMode::Repeat;
    JetTexSourceEncoding sourceEncoding = JetTexSourceEncoding::Png;
    std::string importSource;
    std::vector<std::uint8_t> payload;
};

[[nodiscard]] Core::RuntimeResult ValidateJetTex(const JetTexData& texture);
[[nodiscard]] Core::RuntimeResult EncodeJetTex(const JetTexData& texture,
                                               std::vector<std::uint8_t>& outBytes);
[[nodiscard]] Core::RuntimeResult DecodeJetTex(Asset::ByteView bytes, JetTexData& outTexture);

// Validates the JETTEX01 header (up to kMaxJetTexHeaderBytes) against totalFileSize
// and extracts the embedded AssetId without loading the image payload into memory.
[[nodiscard]] Core::RuntimeResult DecodeJetTexHeaderIdentity(Asset::ByteView headerBytes,
                                                             std::uint64_t totalFileSize,
                                                             Asset::AssetId& outAssetId);

} // namespace JetEngine::HostAssetFormat
