#include "JetTexCodec.h"
#include "TestFramework.h"

#include <cstring>

namespace {

using namespace JetEngine;
using namespace JetEngine::HostAssetFormat;

Asset::AssetId MakeTexAssetId(std::uint8_t seed) {
    Asset::AssetId id{};
    for (std::size_t i = 0; i < id.bytes.size(); ++i) {
        id.bytes[i] = static_cast<std::uint8_t>(seed + i);
    }
    return id;
}

JetTexData MakeValidPngTex() {
    JetTexData tex{};
    tex.assetId = MakeTexAssetId(0x21);
    tex.width = 256;
    tex.height = 128;
    tex.colorSpace = JetTexColorSpace::Srgb;
    tex.generateMipmaps = true;
    tex.filterMode = JetTexFilterMode::LinearMipmapLinear;
    tex.wrapS = JetTexWrapMode::Repeat;
    tex.wrapT = JetTexWrapMode::ClampToEdge;
    tex.sourceEncoding = JetTexSourceEncoding::Png;
    tex.importSource = "Sources/Textures/Albedo.png";
    tex.payload = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x01, 0x02, 0x03};
    return tex;
}

JET_TEST("JetTexCodec roundtrips PNG, JPEG, and RGBA8 metadata and payloads") {
    // PNG
    {
        JetTexData input = MakeValidPngTex();
        std::vector<std::uint8_t> encoded;
        JET_CHECK(EncodeJetTex(input, encoded));
        JET_CHECK(std::memcmp(encoded.data(), "JETTEX01", 8) == 0);

        JetTexData decoded{};
        JET_CHECK(DecodeJetTex({encoded.data(), encoded.size()}, decoded));
        JET_CHECK(decoded.assetId == input.assetId);
        JET_CHECK(decoded.width == input.width);
        JET_CHECK(decoded.height == input.height);
        JET_CHECK(decoded.colorSpace == input.colorSpace);
        JET_CHECK(decoded.generateMipmaps == input.generateMipmaps);
        JET_CHECK(decoded.filterMode == input.filterMode);
        JET_CHECK(decoded.wrapS == input.wrapS);
        JET_CHECK(decoded.wrapT == input.wrapT);
        JET_CHECK(decoded.sourceEncoding == input.sourceEncoding);
        JET_CHECK(decoded.importSource == input.importSource);
        JET_CHECK(decoded.payload == input.payload);
    }
    // JPEG + Linear + no mipmaps
    {
        JetTexData input = MakeValidPngTex();
        input.colorSpace = JetTexColorSpace::Linear;
        input.generateMipmaps = false;
        input.filterMode = JetTexFilterMode::Nearest;
        input.wrapS = JetTexWrapMode::MirroredRepeat;
        input.wrapT = JetTexWrapMode::MirroredRepeat;
        input.sourceEncoding = JetTexSourceEncoding::Jpeg;
        input.payload = {0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x10};
        std::vector<std::uint8_t> encoded;
        JET_CHECK(EncodeJetTex(input, encoded));

        JetTexData decoded{};
        JET_CHECK(DecodeJetTex({encoded.data(), encoded.size()}, decoded));
        JET_CHECK(decoded.colorSpace == JetTexColorSpace::Linear);
        JET_CHECK(!decoded.generateMipmaps);
        JET_CHECK(decoded.sourceEncoding == JetTexSourceEncoding::Jpeg);
        JET_CHECK(decoded.payload == input.payload);
    }
    // RGBA8 exact width * height * 4
    {
        JetTexData input{};
        input.assetId = MakeTexAssetId(0x33);
        input.width = 2;
        input.height = 2;
        input.colorSpace = JetTexColorSpace::Linear;
        input.generateMipmaps = true;
        input.filterMode = JetTexFilterMode::Linear;
        input.wrapS = JetTexWrapMode::Repeat;
        input.wrapT = JetTexWrapMode::Repeat;
        input.sourceEncoding = JetTexSourceEncoding::Rgba8;
        input.payload.assign(16u, 0x7Fu);
        std::vector<std::uint8_t> encoded;
        JET_CHECK(EncodeJetTex(input, encoded));

        JetTexData decoded{};
        JET_CHECK(DecodeJetTex({encoded.data(), encoded.size()}, decoded));
        JET_CHECK(decoded.sourceEncoding == JetTexSourceEncoding::Rgba8);
        JET_CHECK(decoded.payload.size() == 16u);
    }
}

JET_TEST(
    "JetTexCodec rejects corrupt headers, bounds, enums, and mismatched payloads without mutating output") {
    std::vector<std::uint8_t> encoded;
    JET_CHECK(EncodeJetTex(MakeValidPngTex(), encoded));

    JetTexData sentinel{};
    sentinel.width = 42;

    // Corrupt magic & version
    {
        auto bad = encoded;
        bad[0] = 'X';
        JET_CHECK(!DecodeJetTex({bad.data(), bad.size()}, sentinel));
        JET_CHECK(sentinel.width == 42u);
    }
    {
        auto bad = encoded;
        bad[8] = 2;
        JET_CHECK(!DecodeJetTex({bad.data(), bad.size()}, sentinel));
        JET_CHECK(sentinel.width == 42u);
    }
    // Truncated / trailing bytes
    {
        JET_CHECK(!DecodeJetTex({encoded.data(), encoded.size() - 1}, sentinel));
        auto bad = encoded;
        bad.push_back(0);
        JET_CHECK(!DecodeJetTex({bad.data(), bad.size()}, sentinel));
        JET_CHECK(sentinel.width == 42u);
    }
    // Invalid boolean generateMipmaps byte (offset: 8+4+16+4+4+1 = 37)
    {
        auto bad = encoded;
        bad[37] = 2;
        JET_CHECK(!DecodeJetTex({bad.data(), bad.size()}, sentinel));
        JET_CHECK(sentinel.width == 42u);
    }

    // Encode validation checks
    std::vector<std::uint8_t> out;
    {
        auto t = MakeValidPngTex();
        t.assetId = {};
        JET_CHECK(!EncodeJetTex(t, out));
    }
    {
        auto t = MakeValidPngTex();
        t.width = 0;
        JET_CHECK(!EncodeJetTex(t, out));
        t.width = kMaxJetTexDimension + 1;
        JET_CHECK(!EncodeJetTex(t, out));
    }
    {
        auto t = MakeValidPngTex();
        t.colorSpace = static_cast<JetTexColorSpace>(9);
        JET_CHECK(!EncodeJetTex(t, out));
    }
    {
        auto t = MakeValidPngTex();
        t.sourceEncoding = static_cast<JetTexSourceEncoding>(0);
        JET_CHECK(!EncodeJetTex(t, out));
    }
    {
        auto t = MakeValidPngTex();
        t.payload.clear();
        JET_CHECK(!EncodeJetTex(t, out));
    }
    {
        auto t = MakeValidPngTex();
        t.width = 4;
        t.height = 4;
        t.sourceEncoding = JetTexSourceEncoding::Rgba8;
        t.payload.assign(10, 0); // must be 64
        JET_CHECK(!EncodeJetTex(t, out));
    }
    {
        auto t = MakeValidPngTex();
        t.importSource = "C:\\Bad\\Path.png";
        JET_CHECK(!EncodeJetTex(t, out));
    }
}

JET_TEST(
    "DecodeJetTexHeaderIdentity validates header and large totalFileSize without reading payload") {
    const auto tex = MakeValidPngTex();
    std::vector<std::uint8_t> encoded;
    JET_CHECK(EncodeJetTex(tex, encoded));

    Asset::AssetId parsedId{};
    JET_CHECK(
        DecodeJetTexHeaderIdentity({encoded.data(), encoded.size()}, encoded.size(), parsedId));
    JET_CHECK(parsedId == tex.assetId);

    // Mismatched totalFileSize must fail without touching outAssetId
    Asset::AssetId untouched = tex.assetId;
    JET_CHECK(!DecodeJetTexHeaderIdentity({encoded.data(), encoded.size()}, encoded.size() + 1,
                                          untouched));
    JET_CHECK(untouched == tex.assetId);

    // Simulated 16384x16384 RGBA8 header (1 GiB payload) validated using only header bytes
    std::vector<std::uint8_t> hugeHeader;
    hugeHeader.insert(hugeHeader.end(), std::begin(kJetTexMagic), std::end(kJetTexMagic));
    auto pushU32 = [&](std::uint32_t v) {
        hugeHeader.push_back(static_cast<std::uint8_t>(v & 0xFFu));
        hugeHeader.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
        hugeHeader.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
        hugeHeader.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
    };
    pushU32(kJetTexVersion);
    hugeHeader.insert(hugeHeader.end(), tex.assetId.bytes.begin(), tex.assetId.bytes.end());
    pushU32(16384u);
    pushU32(16384u);
    hugeHeader.push_back(static_cast<std::uint8_t>(JetTexColorSpace::Linear));
    hugeHeader.push_back(0u);
    hugeHeader.push_back(static_cast<std::uint8_t>(JetTexFilterMode::Linear));
    hugeHeader.push_back(static_cast<std::uint8_t>(JetTexWrapMode::Repeat));
    hugeHeader.push_back(static_cast<std::uint8_t>(JetTexWrapMode::Repeat));
    hugeHeader.push_back(static_cast<std::uint8_t>(JetTexSourceEncoding::Rgba8));
    pushU32(kMaxJetTexPayloadBytes);
    pushU32(0u); // empty importSource
    Asset::AssetId hugeId{};
    JET_CHECK(DecodeJetTexHeaderIdentity(
        {hugeHeader.data(), hugeHeader.size()},
        hugeHeader.size() + static_cast<std::uint64_t>(kMaxJetTexPayloadBytes), hugeId));
    JET_CHECK(hugeId == tex.assetId);
}

} // namespace
