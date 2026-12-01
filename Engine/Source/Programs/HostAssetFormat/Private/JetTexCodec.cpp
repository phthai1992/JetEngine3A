#include "JetTexCodec.h"

#include <cstring>

namespace JetEngine::HostAssetFormat {

namespace {

Core::RuntimeResult Fail(Core::RuntimeResultCode code, const char* message) {
    return Core::RuntimeResult::Failure(code, "HostAssetFormat.JetTex", message,
                                        Core::RuntimeResultSeverity::Recoverable);
}

void WriteU32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
}

void WriteBytes(std::vector<std::uint8_t>& out, const void* data, std::size_t size) {
    const auto* ptr = static_cast<const std::uint8_t*>(data);
    out.insert(out.end(), ptr, ptr + size);
}

[[nodiscard]] bool IsValidColorSpace(JetTexColorSpace value) noexcept {
    const auto raw = static_cast<std::uint8_t>(value);
    return raw <= static_cast<std::uint8_t>(JetTexColorSpace::Srgb);
}

[[nodiscard]] bool IsValidFilterMode(JetTexFilterMode value) noexcept {
    const auto raw = static_cast<std::uint8_t>(value);
    return raw <= static_cast<std::uint8_t>(JetTexFilterMode::NearestMipmapLinear);
}

[[nodiscard]] bool IsValidWrapMode(JetTexWrapMode value) noexcept {
    const auto raw = static_cast<std::uint8_t>(value);
    return raw <= static_cast<std::uint8_t>(JetTexWrapMode::MirroredRepeat);
}

[[nodiscard]] bool IsValidSourceEncoding(JetTexSourceEncoding value) noexcept {
    const auto raw = static_cast<std::uint8_t>(value);
    return raw >= static_cast<std::uint8_t>(JetTexSourceEncoding::Png) &&
           raw <= static_cast<std::uint8_t>(JetTexSourceEncoding::Rgba8);
}

struct ByteReader final {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    std::size_t cursor = 0;

    [[nodiscard]] bool Has(std::size_t n) const noexcept {
        return cursor <= size && n <= (size - cursor);
    }

    [[nodiscard]] bool ReadBytes(void* dst, std::size_t n) noexcept {
        if (!Has(n)) {
            return false;
        }
        if (n > 0) {
            std::memcpy(dst, data + cursor, n);
            cursor += n;
        }
        return true;
    }

    [[nodiscard]] bool ReadU8(std::uint8_t& out) noexcept {
        if (!Has(1)) {
            return false;
        }
        out = data[cursor++];
        return true;
    }

    [[nodiscard]] bool ReadU32(std::uint32_t& out) noexcept {
        if (!Has(4)) {
            return false;
        }
        out = static_cast<std::uint32_t>(data[cursor]) |
              (static_cast<std::uint32_t>(data[cursor + 1]) << 8) |
              (static_cast<std::uint32_t>(data[cursor + 2]) << 16) |
              (static_cast<std::uint32_t>(data[cursor + 3]) << 24);
        cursor += 4;
        return true;
    }

    [[nodiscard]] bool ReadString(std::uint32_t maxLen, std::string& out) {
        std::uint32_t len = 0;
        if (!ReadU32(len) || len > maxLen || !Has(len)) {
            return false;
        }
        out.assign(reinterpret_cast<const char*>(data + cursor), len);
        cursor += len;
        return true;
    }
};

} // namespace

Core::RuntimeResult ValidateJetTex(const JetTexData& texture) {
    if (!texture.assetId.IsValid()) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid texture assetId.");
    }
    if (texture.width < kMinJetTexDimension || texture.width > kMaxJetTexDimension ||
        texture.height < kMinJetTexDimension || texture.height > kMaxJetTexDimension) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "Texture dimensions out of range (1..16384).");
    }
    if (!IsValidColorSpace(texture.colorSpace)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid texture colorSpace.");
    }
    if (!IsValidFilterMode(texture.filterMode)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid texture filterMode.");
    }
    if (!IsValidWrapMode(texture.wrapS) || !IsValidWrapMode(texture.wrapT)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid texture wrap mode.");
    }
    if (!IsValidSourceEncoding(texture.sourceEncoding)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid texture sourceEncoding.");
    }
    if (!IsValidImportSource(texture.importSource)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid texture importSource.");
    }
    if (texture.payload.empty() || texture.payload.size() > kMaxJetTexPayloadBytes) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Texture payload size out of bounds.");
    }
    if (texture.sourceEncoding == JetTexSourceEncoding::Rgba8) {
        const std::uint64_t expectedBytes =
            std::uint64_t(texture.width) * std::uint64_t(texture.height) * 4u;
        if (texture.payload.size() != expectedBytes) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "RGBA8 payload size does not match width * height * 4.");
        }
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult EncodeJetTex(const JetTexData& texture, std::vector<std::uint8_t>& outBytes) {
    auto validation = ValidateJetTex(texture);
    if (!validation) {
        return validation;
    }

    std::vector<std::uint8_t> buf;
    buf.reserve(50u + texture.importSource.size() + texture.payload.size());

    WriteBytes(buf, kJetTexMagic, sizeof(kJetTexMagic));
    WriteU32(buf, kJetTexVersion);
    WriteBytes(buf, texture.assetId.bytes.data(), texture.assetId.bytes.size());
    WriteU32(buf, texture.width);
    WriteU32(buf, texture.height);
    buf.push_back(static_cast<std::uint8_t>(texture.colorSpace));
    buf.push_back(texture.generateMipmaps ? 1u : 0u);
    buf.push_back(static_cast<std::uint8_t>(texture.filterMode));
    buf.push_back(static_cast<std::uint8_t>(texture.wrapS));
    buf.push_back(static_cast<std::uint8_t>(texture.wrapT));
    buf.push_back(static_cast<std::uint8_t>(texture.sourceEncoding));
    WriteU32(buf, static_cast<std::uint32_t>(texture.payload.size()));
    WriteU32(buf, static_cast<std::uint32_t>(texture.importSource.size()));
    WriteBytes(buf, texture.importSource.data(), texture.importSource.size());
    WriteBytes(buf, texture.payload.data(), texture.payload.size());

    outBytes = std::move(buf);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult DecodeJetTex(Asset::ByteView bytes, JetTexData& outTexture) {
    if (!bytes.data && bytes.size != 0) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Null byte buffer with non-zero size.");
    }
    ByteReader reader{bytes.data, bytes.size, 0};

    char magic[8]{};
    if (!reader.ReadBytes(magic, sizeof(magic)) ||
        std::memcmp(magic, kJetTexMagic, sizeof(kJetTexMagic)) != 0) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid JETTEX01 magic.");
    }

    std::uint32_t version = 0;
    if (!reader.ReadU32(version) || version != kJetTexVersion) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Unsupported JETTEX01 version.");
    }

    JetTexData candidate{};
    std::uint8_t colorSpaceRaw = 0;
    std::uint8_t generateMipmapsRaw = 0;
    std::uint8_t filterModeRaw = 0;
    std::uint8_t wrapSRaw = 0;
    std::uint8_t wrapTRaw = 0;
    std::uint8_t sourceEncodingRaw = 0;
    std::uint32_t payloadBytes = 0;

    if (!reader.ReadBytes(candidate.assetId.bytes.data(), candidate.assetId.bytes.size()) ||
        !reader.ReadU32(candidate.width) || !reader.ReadU32(candidate.height) ||
        !reader.ReadU8(colorSpaceRaw) || !reader.ReadU8(generateMipmapsRaw) ||
        !reader.ReadU8(filterModeRaw) || !reader.ReadU8(wrapSRaw) || !reader.ReadU8(wrapTRaw) ||
        !reader.ReadU8(sourceEncodingRaw) || !reader.ReadU32(payloadBytes) ||
        !reader.ReadString(static_cast<std::uint32_t>(kMaxImportSourceBytes),
                           candidate.importSource)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Truncated or invalid JETTEX01 header.");
    }

    if (generateMipmapsRaw > 1u) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid generateMipmaps boolean byte.");
    }
    if (payloadBytes == 0 || payloadBytes > kMaxJetTexPayloadBytes) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "JETTEX01 payloadBytes out of bounds.");
    }
    if (reader.cursor > reader.size || (reader.size - reader.cursor) != payloadBytes) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "JETTEX01 payload size mismatch.");
    }

    candidate.colorSpace = static_cast<JetTexColorSpace>(colorSpaceRaw);
    candidate.generateMipmaps = (generateMipmapsRaw != 0);
    candidate.filterMode = static_cast<JetTexFilterMode>(filterModeRaw);
    candidate.wrapS = static_cast<JetTexWrapMode>(wrapSRaw);
    candidate.wrapT = static_cast<JetTexWrapMode>(wrapTRaw);
    candidate.sourceEncoding = static_cast<JetTexSourceEncoding>(sourceEncodingRaw);
    candidate.payload.assign(reader.data + reader.cursor,
                             reader.data + reader.cursor + payloadBytes);
    reader.cursor += payloadBytes;

    auto validation = ValidateJetTex(candidate);
    if (!validation) {
        return validation;
    }

    outTexture = std::move(candidate);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult DecodeJetTexHeaderIdentity(Asset::ByteView headerBytes,
                                               std::uint64_t totalFileSize,
                                               Asset::AssetId& outAssetId) {
    if (!headerBytes.data && headerBytes.size != 0) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Null byte buffer with non-zero size.");
    }
    if (headerBytes.size > totalFileSize) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Header slice exceeds total file size.");
    }
    ByteReader reader{headerBytes.data, headerBytes.size, 0};

    char magic[8]{};
    if (!reader.ReadBytes(magic, sizeof(magic)) ||
        std::memcmp(magic, kJetTexMagic, sizeof(kJetTexMagic)) != 0) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid JETTEX01 magic.");
    }

    std::uint32_t version = 0;
    if (!reader.ReadU32(version) || version != kJetTexVersion) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Unsupported JETTEX01 version.");
    }

    Asset::AssetId id{};
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint8_t colorSpaceRaw = 0;
    std::uint8_t generateMipmapsRaw = 0;
    std::uint8_t filterModeRaw = 0;
    std::uint8_t wrapSRaw = 0;
    std::uint8_t wrapTRaw = 0;
    std::uint8_t sourceEncodingRaw = 0;
    std::uint32_t payloadBytes = 0;
    std::string importSource;

    if (!reader.ReadBytes(id.bytes.data(), id.bytes.size()) || !reader.ReadU32(width) ||
        !reader.ReadU32(height) || !reader.ReadU8(colorSpaceRaw) ||
        !reader.ReadU8(generateMipmapsRaw) || !reader.ReadU8(filterModeRaw) ||
        !reader.ReadU8(wrapSRaw) || !reader.ReadU8(wrapTRaw) || !reader.ReadU8(sourceEncodingRaw) ||
        !reader.ReadU32(payloadBytes) ||
        !reader.ReadString(static_cast<std::uint32_t>(kMaxImportSourceBytes), importSource)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Truncated or invalid JETTEX01 header.");
    }

    if (!id.IsValid()) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid texture assetId.");
    }
    if (width < kMinJetTexDimension || width > kMaxJetTexDimension ||
        height < kMinJetTexDimension || height > kMaxJetTexDimension) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "Texture dimensions out of range (1..16384).");
    }
    if (!IsValidColorSpace(static_cast<JetTexColorSpace>(colorSpaceRaw))) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid texture colorSpace.");
    }
    if (generateMipmapsRaw > 1u) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid generateMipmaps boolean byte.");
    }
    if (!IsValidFilterMode(static_cast<JetTexFilterMode>(filterModeRaw))) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid texture filterMode.");
    }
    if (!IsValidWrapMode(static_cast<JetTexWrapMode>(wrapSRaw)) ||
        !IsValidWrapMode(static_cast<JetTexWrapMode>(wrapTRaw))) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid texture wrap mode.");
    }
    const auto sourceEncoding = static_cast<JetTexSourceEncoding>(sourceEncodingRaw);
    if (!IsValidSourceEncoding(sourceEncoding)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid texture sourceEncoding.");
    }
    if (!IsValidImportSource(importSource)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid texture importSource.");
    }
    if (payloadBytes == 0 || payloadBytes > kMaxJetTexPayloadBytes) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "JETTEX01 payloadBytes out of bounds.");
    }
    if (sourceEncoding == JetTexSourceEncoding::Rgba8) {
        const std::uint64_t expectedBytes = std::uint64_t(width) * std::uint64_t(height) * 4u;
        if (payloadBytes != expectedBytes) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "RGBA8 payload size does not match width * height * 4.");
        }
    }
    if (reader.cursor > totalFileSize || (totalFileSize - reader.cursor) != payloadBytes) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "JETTEX01 payload size mismatch.");
    }

    outAssetId = id;
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::HostAssetFormat
