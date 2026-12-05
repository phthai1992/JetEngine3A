#pragma once
#include "GltfImporter.h"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

struct cgltf_data;
struct cgltf_texture_view;
struct cgltf_material;
struct cgltf_mesh;

namespace JetEngine::AssetCooker::Detail {

struct GltfExtractionState final {
    const cgltf_data* data = nullptr;
    std::filesystem::path sourceDir;
    std::string stem;
    std::vector<std::string>* warnings = nullptr;
    std::set<std::string> emittedWarnings;

    std::map<std::pair<std::size_t, HostAssetFormat::JetTexColorSpace>, int> textureMap;
    std::map<int, int> materialMap;
    ExtractedGltfScene* scene = nullptr;

    void WarnOnce(const std::string& msg);
    Core::RuntimeResult RegisterTexture(const cgltf_texture_view& view,
                                        HostAssetFormat::JetTexColorSpace colorSpace,
                                        int& outTexIdx);
    Core::RuntimeResult RegisterMaterial(const cgltf_material* gltfMat, int& outMatIdx);
    Core::RuntimeResult ExtractMesh(const cgltf_mesh& gltfMesh, std::uint32_t gltfMeshIndex,
                                    const float* bakeMatrix, std::uint32_t outputSourceMeshIndex,
                                    ExtractedMesh& outMesh);
};

} // namespace JetEngine::AssetCooker::Detail
