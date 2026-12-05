#pragma once
// @je-contract: Docs/Architecture/Contracts/assets-and-resources.md | @je-adr: 0016, 0037
#include <cstdint>

namespace JetEngine::Asset {

enum class AssetKind : std::uint32_t {
    Mesh = 1,
    Texture = 2,
    Material = 3,
    WorldDocument = 4,
    LevelDocument = 5,
    ModelDocument = 6,
    Environment = 7
};

struct AssetTypeId final {
    std::uint32_t value = 0;

    [[nodiscard]] constexpr bool IsValid() const noexcept { return value != 0; }
    [[nodiscard]] constexpr bool operator==(const AssetTypeId& other) const noexcept {
        return value == other.value;
    }
    [[nodiscard]] constexpr bool operator!=(const AssetTypeId& other) const noexcept {
        return value != other.value;
    }
    [[nodiscard]] constexpr bool operator<(const AssetTypeId& other) const noexcept {
        return value < other.value;
    }
};

[[nodiscard]] constexpr AssetTypeId MakeAssetTypeId(char a, char b, char c, char d) noexcept {
    return AssetTypeId{
        static_cast<std::uint32_t>(static_cast<std::uint8_t>(a)) |
        (static_cast<std::uint32_t>(static_cast<std::uint8_t>(b)) << 8u) |
        (static_cast<std::uint32_t>(static_cast<std::uint8_t>(c)) << 16u) |
        (static_cast<std::uint32_t>(static_cast<std::uint8_t>(d)) << 24u)};
}

inline constexpr AssetTypeId kAssetTypeMesh = MakeAssetTypeId('M', 'E', 'S', 'H');
inline constexpr AssetTypeId kAssetTypeTexture = MakeAssetTypeId('T', 'E', 'X', '2');
inline constexpr AssetTypeId kAssetTypeMaterial = MakeAssetTypeId('M', 'A', 'T', 'L');
inline constexpr AssetTypeId kAssetTypeWorldDoc = MakeAssetTypeId('W', 'R', 'L', 'D');
inline constexpr AssetTypeId kAssetTypeLevelDoc = MakeAssetTypeId('L', 'E', 'V', 'L');
inline constexpr AssetTypeId kAssetTypeModelDoc = MakeAssetTypeId('M', 'O', 'D', 'L');
inline constexpr AssetTypeId kAssetTypeEnvironment = MakeAssetTypeId('E', 'N', 'V', '1');

[[nodiscard]] constexpr AssetTypeId ToAssetTypeId(AssetKind kind) noexcept {
    switch (kind) {
    case AssetKind::Mesh:
        return kAssetTypeMesh;
    case AssetKind::Texture:
        return kAssetTypeTexture;
    case AssetKind::Material:
        return kAssetTypeMaterial;
    case AssetKind::WorldDocument:
        return kAssetTypeWorldDoc;
    case AssetKind::LevelDocument:
        return kAssetTypeLevelDoc;
    case AssetKind::ModelDocument:
        return kAssetTypeModelDoc;
    case AssetKind::Environment:
        return kAssetTypeEnvironment;
    }
    return AssetTypeId{};
}

[[nodiscard]] constexpr bool FromAssetTypeId(AssetTypeId typeId, AssetKind& out) noexcept {
    if (typeId == kAssetTypeMesh) {
        out = AssetKind::Mesh;
        return true;
    }
    if (typeId == kAssetTypeTexture) {
        out = AssetKind::Texture;
        return true;
    }
    if (typeId == kAssetTypeMaterial) {
        out = AssetKind::Material;
        return true;
    }
    if (typeId == kAssetTypeWorldDoc) {
        out = AssetKind::WorldDocument;
        return true;
    }
    if (typeId == kAssetTypeLevelDoc) {
        out = AssetKind::LevelDocument;
        return true;
    }
    if (typeId == kAssetTypeModelDoc) {
        out = AssetKind::ModelDocument;
        return true;
    }
    if (typeId == kAssetTypeEnvironment) {
        out = AssetKind::Environment;
        return true;
    }
    return false;
}

} // namespace JetEngine::Asset
