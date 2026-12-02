#pragma once

#include "AssetId.h"
#include "AssetPayloadRegistry.h"
#include "AssetTypeId.h"
#include "CookedPayload.h"
#include "RuntimeResult.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace JetEngine::AssetCooker {

using Bytes = std::vector<std::uint8_t>;

inline void AppendU16(Bytes& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
}

inline void AppendU32(Bytes& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
}

inline void AppendU64(Bytes& out, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        out.push_back(static_cast<std::uint8_t>((v >> (i * 8)) & 0xFFu));
    }
}

inline void AppendFloat(Bytes& out, float v) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    AppendU32(out, bits);
}

template <typename T> inline void AppendRaw(Bytes& out, const T& value) {
    const auto* p = reinterpret_cast<const std::uint8_t*>(&value);
    out.insert(out.end(), p, p + sizeof(T));
}

[[nodiscard]] Asset::ContentKey HashBytes(const Bytes& bytes) noexcept;

struct CookedChunkInput final {
    std::uint32_t tag = 0;
    std::uint32_t count = 0;
    std::uint32_t stride = 0;
    std::uint32_t aux = 0;
    Bytes bytes;
};

struct CookedAssetRecord final {
    Asset::AssetId id{};
    Asset::ContentKey key{};
    Asset::ContentKey digest{};
    std::uint32_t kind = 0;
    Asset::AssetTypeId typeId{};
    std::string relPath;
    std::uint64_t byteSize = 0;
    std::vector<Asset::AssetId> dependencies;
    Bytes bytes;
};

struct CookedShaderRecord final {
    Asset::ContentKey key{};
    std::uint32_t layoutKey = 1;
    std::uint32_t layoutVersion = 1;
    std::uint32_t variant = 1;
    std::string vertex;
    std::string fragment;
};

struct CookedMaterialPackageRecord final {
    Asset::ContentKey key{};
    std::string path;
    std::uint64_t byteSize = 0;
    Asset::ContentKey digest{};
    std::uint32_t materialVariant = 1;
    std::uint32_t layoutVersion = 1;
};

[[nodiscard]] Core::RuntimeResult EncodeEnvelope(const char* toolTag, const char* magic,
                                                 std::uint32_t version, Asset::AssetId id,
                                                 std::uint32_t kind,
                                                 const std::vector<CookedChunkInput>& chunks,
                                                 const Bytes& dependency,
                                                 CookedAssetRecord& outRecord);

[[nodiscard]] Core::RuntimeResult EncodeEnvelope(
    const char* toolTag, const char* magic, std::uint32_t version, Asset::AssetId id,
    Asset::AssetTypeId typeId, const std::vector<CookedChunkInput>& chunks, const Bytes& dependency,
    const Asset::AssetPayloadRegistry& registry, CookedAssetRecord& outRecord);

[[nodiscard]] const char* VariantNameForId(std::uint32_t variantId) noexcept;

[[nodiscard]] Core::RuntimeResult LoadCompiledMaterialPackage(
    const std::filesystem::path& materialRoot, const std::string& platform, std::uint32_t variantId,
    CookedMaterialPackageRecord& outPkg, Bytes& outBytes);

[[nodiscard]] Core::RuntimeResult ComputeShaderMaterialKey(const std::filesystem::path& shaderRoot,
                                                           const std::string& platform,
                                                           std::uint32_t variantId,
                                                           Asset::ContentKey& outKey);

} // namespace JetEngine::AssetCooker
