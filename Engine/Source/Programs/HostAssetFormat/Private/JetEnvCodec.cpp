#include "JetEnvCodec.h"

#include <cmath>
#include <cstring>

namespace JetEngine::HostAssetFormat {
namespace {

constexpr std::size_t kJetEnvHeaderFixedBytes =
    8 + 4 + 16 + 4 + 4 + 4 + 4 + 4 + 4 + 8 + 4; // 64 bytes

Core::RuntimeResult Fail(Core::RuntimeResultCode code, const char* message) {
    return Core::RuntimeResult::Failure(code, "HostAssetFormat.JetEnv", message,
                                        Core::RuntimeResultSeverity::Recoverable);
}

bool IsPowerOfTwo(std::uint32_t value) noexcept {
    return value != 0 && (value & (value - 1u)) == 0;
}

void AppendU32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::uint8_t>((v >> (i * 8)) & 0xFFu));
    }
}

void AppendU64(std::vector<std::uint8_t>& out, std::uint64_t v) {
    for (unsigned i = 0; i < 8; ++i) {
        out.push_back(static_cast<std::uint8_t>((v >> (i * 8)) & 0xFFu));
    }
}

void AppendF32(std::vector<std::uint8_t>& out, float v) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    AppendU32(out, bits);
}

std::uint32_t ReadU32(const std::uint8_t* p) noexcept {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) |
           (std::uint32_t(p[3]) << 24);
}

std::uint64_t ReadU64(const std::uint8_t* p) noexcept {
    return std::uint64_t(ReadU32(p)) | (std::uint64_t(ReadU32(p + 4)) << 32);
}

float ReadF32(const std::uint8_t* p) noexcept {
    const std::uint32_t bits = ReadU32(p);
    float v = 0.0F;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
}

} // namespace

Core::RuntimeResult ValidateJetEnv(const JetEnvData& env) {
    if (!env.assetId.IsValid()) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "JetEnv assetId must be non-zero.");
    }
    if (env.sourceEncoding != JetEnvSourceEncoding::Hdr &&
        env.sourceEncoding != JetEnvSourceEncoding::Exr) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "JetEnv sourceEncoding must be HDR (1) or EXR (2).");
    }
    if (!IsPowerOfTwo(env.iblSizeDesktop) || env.iblSizeDesktop < kJetEnvMinIblSize ||
        env.iblSizeDesktop > kJetEnvMaxIblSize || !IsPowerOfTwo(env.iblSizeMobile) ||
        env.iblSizeMobile < kJetEnvMinIblSize || env.iblSizeMobile > kJetEnvMaxIblSize) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "JetEnv IBL sizes must be power-of-two in [16, 1024].");
    }
    if (!IsPowerOfTwo(env.skyboxSizeDesktop) || env.skyboxSizeDesktop < kJetEnvMinSkyboxSize ||
        env.skyboxSizeDesktop > kJetEnvMaxSkyboxSize || !IsPowerOfTwo(env.skyboxSizeMobile) ||
        env.skyboxSizeMobile < kJetEnvMinSkyboxSize ||
        env.skyboxSizeMobile > kJetEnvMaxSkyboxSize) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "JetEnv skybox sizes must be power-of-two in [16, 4096].");
    }
    if (!std::isfinite(env.defaultIntensityLux) || env.defaultIntensityLux < 0.0F) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "JetEnv defaultIntensityLux must be finite and non-negative.");
    }
    if (env.importSource.size() > kMaxJetEnvImportSourceBytes) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "JetEnv importSource exceeds 1024 bytes.");
    }
    if (env.sourceBytes.empty() || env.sourceBytes.size() > kMaxJetEnvPayloadBytes) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "JetEnv source payload must be in (0, 128 MiB].");
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult EncodeJetEnv(const JetEnvData& env, std::vector<std::uint8_t>& outBytes) {
    const auto valid = ValidateJetEnv(env);
    if (!valid) {
        return valid;
    }

    std::vector<std::uint8_t> encoded;
    encoded.reserve(kJetEnvHeaderFixedBytes + env.importSource.size() + env.sourceBytes.size());

    encoded.insert(encoded.end(), kJetEnvMagic, kJetEnvMagic + 8);
    AppendU32(encoded, kJetEnvVersion);
    encoded.insert(encoded.end(), env.assetId.bytes.begin(), env.assetId.bytes.end());
    AppendU32(encoded, static_cast<std::uint32_t>(env.sourceEncoding));
    AppendU32(encoded, env.iblSizeDesktop);
    AppendU32(encoded, env.iblSizeMobile);
    AppendU32(encoded, env.skyboxSizeDesktop);
    AppendU32(encoded, env.skyboxSizeMobile);
    AppendF32(encoded, env.defaultIntensityLux);
    AppendU64(encoded, static_cast<std::uint64_t>(env.sourceBytes.size()));
    AppendU32(encoded, static_cast<std::uint32_t>(env.importSource.size()));
    encoded.insert(encoded.end(), env.importSource.begin(), env.importSource.end());
    encoded.insert(encoded.end(), env.sourceBytes.begin(), env.sourceBytes.end());

    outBytes = std::move(encoded);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult DecodeJetEnv(Asset::ByteView bytes, JetEnvData& outEnv) {
    if (!bytes.data || bytes.size < kJetEnvHeaderFixedBytes) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "JetEnv buffer is smaller than the fixed header.");
    }
    const std::uint8_t* p = bytes.data;
    if (std::memcmp(p, kJetEnvMagic, 8) != 0) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "JetEnv magic mismatch.");
    }
    const std::uint32_t version = ReadU32(p + 8);
    if (version != kJetEnvVersion) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Unsupported JetEnv version.");
    }

    JetEnvData candidate{};
    std::memcpy(candidate.assetId.bytes.data(), p + 12, 16);
    const std::uint32_t rawEncoding = ReadU32(p + 28);
    if (rawEncoding != static_cast<std::uint32_t>(JetEnvSourceEncoding::Hdr) &&
        rawEncoding != static_cast<std::uint32_t>(JetEnvSourceEncoding::Exr)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid JetEnv sourceEncoding.");
    }
    candidate.sourceEncoding = static_cast<JetEnvSourceEncoding>(rawEncoding);
    candidate.iblSizeDesktop = ReadU32(p + 32);
    candidate.iblSizeMobile = ReadU32(p + 36);
    candidate.skyboxSizeDesktop = ReadU32(p + 40);
    candidate.skyboxSizeMobile = ReadU32(p + 44);
    candidate.defaultIntensityLux = ReadF32(p + 48);
    const std::uint64_t payloadBytes = ReadU64(p + 52);
    const std::uint32_t importSourceLen = ReadU32(p + 60);

    if (importSourceLen > kMaxJetEnvImportSourceBytes) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "JetEnv importSource length exceeds 1024 bytes.");
    }
    if (payloadBytes == 0 || payloadBytes > kMaxJetEnvPayloadBytes) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "JetEnv payloadBytes out of allowed range.");
    }

    const std::uint64_t expectedTotal =
        std::uint64_t(kJetEnvHeaderFixedBytes) + std::uint64_t(importSourceLen) + payloadBytes;
    if (expectedTotal != bytes.size) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "JetEnv buffer size does not match header lengths.");
    }

    const std::uint8_t* cursor = p + kJetEnvHeaderFixedBytes;
    candidate.importSource.assign(reinterpret_cast<const char*>(cursor), importSourceLen);
    cursor += importSourceLen;
    candidate.sourceBytes.assign(cursor, cursor + static_cast<std::size_t>(payloadBytes));

    const auto valid = ValidateJetEnv(candidate);
    if (!valid) {
        return valid;
    }

    outEnv = std::move(candidate);
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::HostAssetFormat
