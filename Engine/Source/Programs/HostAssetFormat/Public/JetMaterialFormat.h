#pragma once

#include "AssetId.h"
#include "HostAssetPaths.h"
#include "RuntimeResult.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace JetEngine::HostAssetFormat {

inline constexpr std::string_view kJetMaterialFormat = "jetmat";
inline constexpr std::uint32_t kJetMaterialVersion = 1;

enum class JetMasterMaterial : std::uint8_t {
    StandardPbr = 0,
    Unlit = 1,
};

enum class JetAlphaMode : std::uint8_t {
    Opaque = 0,
    Mask = 1,
    Blend = 2,
};

struct JetMaterialParameters final {
    std::array<float, 4> baseColorFactor{1.0f, 1.0f, 1.0f, 1.0f};
    float metallicFactor = 1.0f;
    float roughnessFactor = 1.0f;
    float normalScale = 1.0f;
    float occlusionStrength = 1.0f;
    std::array<float, 3> emissiveFactor{0.0f, 0.0f, 0.0f};
};

struct JetMaterialTextures final {
    std::string baseColorMap;
    std::string metallicRoughnessMap;
    std::string normalMap;
    std::string occlusionMap;
    std::string emissiveMap;
};

struct JetMaterialDesc final {
    Asset::AssetId assetId{};
    std::string importSource;
    JetMasterMaterial masterMaterial = JetMasterMaterial::StandardPbr;
    JetAlphaMode alphaMode = JetAlphaMode::Opaque;
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
    JetMaterialParameters parameters{};
    JetMaterialTextures textures{};
};

[[nodiscard]] std::string_view ToString(JetMasterMaterial value) noexcept;
[[nodiscard]] bool TryParseMasterMaterial(std::string_view text,
                                          JetMasterMaterial& outValue) noexcept;

[[nodiscard]] std::string_view ToString(JetAlphaMode value) noexcept;
[[nodiscard]] bool TryParseAlphaMode(std::string_view text, JetAlphaMode& outValue) noexcept;

[[nodiscard]] Core::RuntimeResult ValidateJetMaterial(const JetMaterialDesc& material);

// Serializes a validated JetMaterialDesc into deterministic, locale-independent TOML v1.
// Leaves outToml unchanged on failure.
[[nodiscard]] Core::RuntimeResult SerializeJetMaterialToml(const JetMaterialDesc& material,
                                                           std::string& outToml);

} // namespace JetEngine::HostAssetFormat
