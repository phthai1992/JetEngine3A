#pragma once
// @je-contract: Docs/Architecture/Contracts/cooked-content.md | @je-adr: 0033, 0037
#include "AssetId.h"
#include "AssetTypeId.h"
#include "RuntimeResult.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace JetEngine::Asset {
struct ByteView final {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
};
inline constexpr std::uint32_t kCookedEnvelopeVersion3 = 3;
inline constexpr std::uint32_t kChunkTagMeshSlots = 6;
inline constexpr std::uint32_t kChunkTagMeshSections = 7;
inline constexpr std::uint32_t kChunkTagEnvInfo = 8;
inline constexpr std::uint32_t kChunkTagEnvSh3 = 9;
inline constexpr std::uint32_t kChunkTagEnvIblMips = 10;
inline constexpr std::uint32_t kChunkTagEnvSkybox = 11;
inline constexpr std::uint32_t kChunkTagDeps = 0x53504544u;

inline constexpr std::uint32_t kCookedEnvFormatR11G11B10F = 1;
inline constexpr std::size_t kCookedEnvInfoByteSize = 24;
inline constexpr std::size_t kCookedEnvSh3Count = 9;
inline constexpr std::size_t kCookedEnvSh3ByteSize = 108;

struct CookedEnvironmentDesc final {
    std::uint32_t format = kCookedEnvFormatR11G11B10F;
    std::uint32_t iblSize = 0;
    std::uint32_t iblMipCount = 0;
    std::uint32_t skyboxSize = 0;
    float defaultIntensityLux = 30000.0f;
    std::uint32_t flags = 0;
    std::array<std::array<float, 3>, kCookedEnvSh3Count> sh3Irradiance{};
    ByteView iblMips{};
    ByteView skybox{};
};

enum class MaterialTemplateKind : std::uint8_t {
    UnlitColor = 1,
    UnlitTextured = 2,
    StandardPbrOpaque = 3,
    StandardPbrMasked = 4,
    StandardPbrTransparent = 5
};
inline constexpr std::uint32_t kCookedMaterialV2Version = 2;
inline constexpr std::size_t kCookedMaterialTextureSlots = 5;
inline constexpr std::size_t kCookedMaterialV2ByteSize = 176;
inline constexpr std::uint32_t kMaterialTextureMaskAll = 0x1Fu;

struct CookedMaterialDesc final {
    std::uint32_t version = 1;
    MaterialTemplateKind templateKind = MaterialTemplateKind::UnlitColor;
    bool doubleSided = false;
    ContentKey templateKey{};
    std::array<float, 4> baseColorFactor{1.0f, 1.0f, 1.0f, 1.0f};
    std::array<float, 3> emissiveFactor{0.0f, 0.0f, 0.0f};
    float metallicFactor = 1.0f;
    float roughnessFactor = 1.0f;
    float normalScale = 1.0f;
    float occlusionStrength = 1.0f;
    float alphaCutoff = 0.5f;
    std::uint32_t textureMask = 0;
    std::array<AssetId, kCookedMaterialTextureSlots> textures{};
};
struct CookedPayloadDesc final {
    AssetId id;
    ContentKey key;
    ContentKey digest; // SHA256 of the complete encoded file, from the manifest
    AssetKind kind = AssetKind::Mesh;
    std::uint64_t byteSize = 0;
    AssetTypeId typeId{};

    [[nodiscard]] constexpr AssetTypeId ResolvedTypeId() const noexcept {
        return typeId.IsValid() ? typeId : ToAssetTypeId(kind);
    }
};
struct CookedValidationLimits final {
    std::uint64_t maxPayloadBytes = 64ULL * 1024 * 1024;
    std::uint32_t maxVertices = 1024 * 1024;
    std::uint32_t maxIndices = 3 * 1024 * 1024;
    std::uint32_t maxTextureDimension = 16384;
};
struct CookedChunk final {
    std::uint32_t tag = 0, count = 0;
    std::uint64_t offset = 0, length = 0;
    std::uint32_t stride = 0, auxiliary = 0;
};
struct CookedPayloadView final {
    ByteView bytes;
    CookedPayloadDesc descriptor;
    std::array<CookedChunk, 64> chunks{};
    std::uint32_t chunkCount = 0;
};
// No payload-sized allocation or native types; unchanged output on rejection.
[[nodiscard]] Core::RuntimeResult ValidateCookedPayload(ByteView bytes,
                                                        const CookedPayloadDesc& expected,
                                                        const CookedValidationLimits& limits,
                                                        CookedPayloadView& output);
[[nodiscard]] Core::RuntimeResult DecodeCookedMaterial(const CookedPayloadView& payload,
                                                       CookedMaterialDesc& output) noexcept;
[[nodiscard]] Core::RuntimeResult DecodeCookedEnvironment(const CookedPayloadView& payload,
                                                          CookedEnvironmentDesc& output) noexcept;
[[nodiscard]] ContentKey ComputeSha256(ByteView bytes) noexcept;
[[nodiscard]] bool IsPortableCookedPath(const char* path) noexcept;
} // namespace JetEngine::Asset
