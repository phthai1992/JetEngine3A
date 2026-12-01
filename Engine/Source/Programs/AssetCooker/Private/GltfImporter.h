#pragma once

#include "AssetId.h"
#include "ImportCommon.h"
#include "JetMaterialFormat.h"
#include "JetMeshCodec.h"
#include "JetTexCodec.h"
#include "RuntimeResult.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace JetEngine::AssetCooker {

[[nodiscard]] bool IsSupportedGltfExtension(const std::filesystem::path& path);

struct ExtractedTexture final {
    std::string suggestedName; // sanitized stem without prefix/extension
    HostAssetFormat::JetTexColorSpace colorSpace = HostAssetFormat::JetTexColorSpace::Srgb;
    HostAssetFormat::JetTexFilterMode filterMode =
        HostAssetFormat::JetTexFilterMode::LinearMipmapLinear;
    HostAssetFormat::JetTexWrapMode wrapS = HostAssetFormat::JetTexWrapMode::Repeat;
    HostAssetFormat::JetTexWrapMode wrapT = HostAssetFormat::JetTexWrapMode::Repeat;
    std::vector<std::uint8_t> imageBytes;
};

struct ExtractedMaterial final {
    std::string suggestedName; // sanitized name without M_ / .jetmat
    std::string slotKey;       // sanitized ASCII slot key
    bool isDefaultFallback = false;
    HostAssetFormat::JetMasterMaterial masterMaterial =
        HostAssetFormat::JetMasterMaterial::StandardPbr;
    HostAssetFormat::JetAlphaMode alphaMode = HostAssetFormat::JetAlphaMode::Opaque;
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
    HostAssetFormat::JetMaterialParameters parameters{};
    int baseColorTexIndex = -1;
    int metallicRoughnessTexIndex = -1;
    int normalTexIndex = -1;
    int occlusionTexIndex = -1;
    int emissiveTexIndex = -1;
};

struct ExtractedMeshSlot final {
    std::string slotKey;
    int materialIndex = -1; // index into ExtractedGltfScene::materials
};

struct ExtractedMesh final {
    std::uint32_t sourceMeshIndex = 0; // glTF mesh index or kSingleMeshBakedSourceIndex
    std::string suggestedName;         // sanitized mesh name
    std::array<float, 3> boundsMin{};
    std::array<float, 3> boundsMax{};
    std::uint32_t indexStride = 2;
    std::vector<ExtractedMeshSlot> slots; // sorted strictly ascending by slotKey
    std::vector<HostAssetFormat::JetMeshSection> sections;
    std::vector<HostAssetFormat::JetMeshVertex> vertices;
    std::vector<std::uint32_t> indices;
};

struct ExtractedModelNode final {
    std::string key;
    bool isMesh = false;
    std::string parentKey;       // "@root" or parent node key
    int extractedMeshIndex = -1; // index into ExtractedGltfScene::meshes (if isMesh)
    std::array<float, 3> translation{0.0f, 0.0f, 0.0f};
    std::array<float, 4> rotation{0.0f, 0.0f, 0.0f, 1.0f};
    std::array<float, 3> scale{1.0f, 1.0f, 1.0f};
};

struct ExtractedGltfScene final {
    std::string stem;
    bool isSingleMesh = false;
    std::vector<ExtractedTexture> textures;
    std::vector<ExtractedMaterial> materials;
    std::vector<ExtractedMesh> meshes;
    std::vector<ExtractedModelNode> modelNodes; // populated when !isSingleMesh
};

[[nodiscard]] Core::RuntimeResult ExtractGltfScene(const std::filesystem::path& sourcePath,
                                                   ExtractedGltfScene& outScene,
                                                   std::vector<std::string>& outWarnings);

// Extracts a specific glTF mesh by index (or single-mesh baked if sourceMeshIndex == kSingleMeshBakedSourceIndex).
[[nodiscard]] Core::RuntimeResult
ExtractGltfSingleMeshByIndex(const std::filesystem::path& sourcePath, std::uint32_t sourceMeshIndex,
                             ExtractedGltfScene& outScene, ExtractedMesh& outMesh,
                             std::vector<std::string>& outWarnings);

[[nodiscard]] std::string SerializeJetModelToml(const Asset::AssetId& modelId,
                                                std::string_view modelName,
                                                const std::vector<ExtractedModelNode>& nodes,
                                                const std::vector<std::string>& meshContentPaths);

[[nodiscard]] Core::RuntimeResult ImportGltf(const ImportOptions& options, ImportReport& outReport);

} // namespace JetEngine::AssetCooker
