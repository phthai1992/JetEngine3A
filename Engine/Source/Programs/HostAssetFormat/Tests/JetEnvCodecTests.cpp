#include "JetEnvCodec.h"
#include "TestFramework.h"

#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

namespace {
using namespace JetEngine;
using namespace JetEngine::HostAssetFormat;

Asset::AssetId MakeAssetId(std::uint8_t seed) {
    Asset::AssetId id{};
    for (std::size_t i = 0; i < id.bytes.size(); ++i) {
        id.bytes[i] = static_cast<std::uint8_t>(seed + i);
    }
    return id;
}

JetEnvData MakeValidEnv() {
    JetEnvData env{};
    env.assetId = MakeAssetId(0x20);
    env.sourceEncoding = JetEnvSourceEncoding::Hdr;
    env.iblSizeDesktop = 128;
    env.iblSizeMobile = 128;
    env.skyboxSizeDesktop = 1024;
    env.skyboxSizeMobile = 512;
    env.defaultIntensityLux = 30000.0F;
    env.importSource = "Environments/Daylight.hdr";
    const char hdrHeader[] = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n\x80\x80\x80\x80";
    env.sourceBytes.assign(reinterpret_cast<const std::uint8_t*>(hdrHeader),
                           reinterpret_cast<const std::uint8_t*>(hdrHeader) + sizeof(hdrHeader) - 1);
    return env;
}

} // namespace

JET_TEST("JetEnvCodec roundtrips valid JETENV01 payload losslessly") {
    const JetEnvData original = MakeValidEnv();
    std::vector<std::uint8_t> encoded;
    JET_CHECK(EncodeJetEnv(original, encoded));
    JET_CHECK(encoded.size() == 64 + original.importSource.size() + original.sourceBytes.size());

    JetEnvData decoded{};
    JET_CHECK(DecodeJetEnv({encoded.data(), encoded.size()}, decoded));
    JET_CHECK(decoded.assetId == original.assetId);
    JET_CHECK(decoded.sourceEncoding == original.sourceEncoding);
    JET_CHECK(decoded.iblSizeDesktop == 128);
    JET_CHECK(decoded.iblSizeMobile == 128);
    JET_CHECK(decoded.skyboxSizeDesktop == 1024);
    JET_CHECK(decoded.skyboxSizeMobile == 512);
    JET_CHECK(std::fabs(decoded.defaultIntensityLux - 30000.0F) < 1e-4F);
    JET_CHECK(decoded.importSource == original.importSource);
    JET_CHECK(decoded.sourceBytes == original.sourceBytes);
}

JET_TEST("JetEnvCodec rejects corrupted headers, truncation, trailing bytes, and bad fields") {
    const JetEnvData original = MakeValidEnv();
    std::vector<std::uint8_t> encoded;
    JET_CHECK(EncodeJetEnv(original, encoded));

    auto ExpectReject = [](const std::vector<std::uint8_t>& buf) {
        JetEnvData out{};
        out.iblSizeDesktop = 999;
        const auto res = DecodeJetEnv({buf.data(), buf.size()}, out);
        JET_CHECK(!res);
        JET_CHECK(out.iblSizeDesktop == 999);
    };

    // Bad magic
    {
        auto bad = encoded;
        bad[0] = 'X';
        ExpectReject(bad);
    }
    // Bad version
    {
        auto bad = encoded;
        bad[8] = 2;
        ExpectReject(bad);
    }
    // Invalid sourceEncoding
    {
        auto bad = encoded;
        bad[28] = 9;
        ExpectReject(bad);
    }
    // Non-power-of-two iblSizeDesktop
    {
        auto bad = encoded;
        bad[32] = 100;
        bad[33] = 0;
        ExpectReject(bad);
    }
    // NaN defaultIntensityLux
    {
        auto bad = encoded;
        const float nan = std::numeric_limits<float>::quiet_NaN();
        std::memcpy(bad.data() + 48, &nan, sizeof(nan));
        ExpectReject(bad);
    }
    // Truncated payload
    {
        auto bad = encoded;
        bad.pop_back();
        ExpectReject(bad);
    }
    // Trailing garbage
    {
        auto bad = encoded;
        bad.push_back(0x42);
        ExpectReject(bad);
    }
    // Empty / too short
    {
        std::vector<std::uint8_t> shortBuf(16, 0);
        ExpectReject(shortBuf);
    }
    // Oversized importSource (> 1024B)
    {
        JetEnvData badEnv = original;
        badEnv.importSource.assign(1025, 'a');
        std::vector<std::uint8_t> out;
        JET_CHECK(!EncodeJetEnv(badEnv, out));
    }
}
