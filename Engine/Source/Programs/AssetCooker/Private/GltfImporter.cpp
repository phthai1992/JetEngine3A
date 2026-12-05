#include "GltfImporter.h"

#include "HostAssetPaths.h"
#include "GltfImportUtils.h"
#include "GltfPrimitiveExtractor.h"
#include "ImageImporter.h"

#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#include "mikktspace.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>

namespace JetEngine::AssetCooker {

namespace fs = std::filesystem;

using namespace Detail;

namespace {

inline constexpr std::uint32_t kMaxModelNodesLimit = 63;
inline constexpr std::uint32_t kMaxModelDirectDepsLimit = 64;


struct CgltfGuard final {
    std::vector<std::uint8_t> fileBytes;
    cgltf_data* data = nullptr;
    ~CgltfGuard() {
        if (data) {
            cgltf_free(data);
        }
    }
};

Core::RuntimeResult LoadAndValidateCgltf(const fs::path& sourcePath, CgltfGuard& outGuard,
                                         std::vector<std::string>& outWarnings) {
    if (!IsSupportedGltfExtension(sourcePath)) {
        return Fail(Core::RuntimeResultCode::Unsupported,
                    "Unsupported glTF extension (expected .glb or .gltf).");
    }
    if (const auto r = ReadFileBytes(sourcePath, outGuard.fileBytes); !r) {
        return r;
    }

    cgltf_options opts{};
    cgltf_data* data = nullptr;
    const cgltf_result parseRes =
        cgltf_parse(&opts, outGuard.fileBytes.data(), outGuard.fileBytes.size(), &data);
    if (parseRes != cgltf_result_success || !data) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Failed to parse glTF/GLB file.");
    }
    outGuard.data = data;

    if (const auto r = CheckUnsupportedExtensions(data); !r) {
        return r;
    }

    const fs::path sourceDir =
        sourcePath.has_parent_path() ? sourcePath.parent_path() : fs::current_path();
    if (const auto r = ValidateAllExternalUris(data, sourceDir); !r) {
        return r;
    }

    const std::string pathStr = sourcePath.string();
    const cgltf_result bufRes = cgltf_load_buffers(&opts, data, pathStr.c_str());
    if (bufRes != cgltf_result_success) {
        return Fail(Core::RuntimeResultCode::IoFailure, "Failed to load glTF buffers.");
    }

    const cgltf_result valRes = cgltf_validate(data);
    if (valRes != cgltf_result_success) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "glTF validation failed.");
    }

    if (data->skins_count > 0) {
        outWarnings.push_back("Ignoring glTF skins.");
    }
    if (data->animations_count > 0) {
        outWarnings.push_back("Ignoring glTF animations.");
    }
    if (data->cameras_count > 0) {
        outWarnings.push_back("Ignoring glTF cameras.");
    }
    bool hasLights = data->lights_count > 0;
    if (!hasLights) {
        for (cgltf_size i = 0; i < data->extensions_used_count; ++i) {
            if (data->extensions_used[i] &&
                std::strcmp(data->extensions_used[i], "KHR_lights_punctual") == 0) {
                hasLights = true;
                break;
            }
        }
    }
    if (hasLights) {
        outWarnings.push_back("Ignoring KHR_lights_punctual.");
    }

    return Core::RuntimeResult::Success();
}

bool NodeHasMeshInSubtree(const cgltf_node* node) {
    if (!node) {
        return false;
    }
    if (node->mesh) {
        return true;
    }
    for (cgltf_size i = 0; i < node->children_count; ++i) {
        if (NodeHasMeshInSubtree(node->children[i])) {
            return true;
        }
    }
    return false;
}

void CollectActiveRoots(const cgltf_data* data, std::vector<const cgltf_node*>& outRoots) {
    const cgltf_scene* scene =
        data->scene ? data->scene : (data->scenes_count > 0 ? &data->scenes[0] : nullptr);
    if (scene && scene->nodes_count > 0) {
        for (cgltf_size i = 0; i < scene->nodes_count; ++i) {
            if (scene->nodes[i]) {
                outRoots.push_back(scene->nodes[i]);
            }
        }
    } else {
        for (cgltf_size i = 0; i < data->nodes_count; ++i) {
            if (!data->nodes[i].parent) {
                outRoots.push_back(&data->nodes[i]);
            }
        }
    }
}

void CollectMeshNodes(const cgltf_node* node, std::vector<const cgltf_node*>& outMeshNodes) {
    if (!node) {
        return;
    }
    if (node->mesh) {
        outMeshNodes.push_back(node);
    }
    for (cgltf_size i = 0; i < node->children_count; ++i) {
        CollectMeshNodes(node->children[i], outMeshNodes);
    }
}

} // namespace

bool IsSupportedGltfExtension(const fs::path& path) {
    const std::string ext = ToLowerAscii(path.extension().string());
    return ext == ".glb" || ext == ".gltf";
}

Core::RuntimeResult ExtractGltfScene(const fs::path& sourcePath, ExtractedGltfScene& outScene,
                                     std::vector<std::string>& outWarnings) {
    CgltfGuard guard{};
    if (const auto r = LoadAndValidateCgltf(sourcePath, guard, outWarnings); !r) {
        return r;
    }
    const cgltf_data* data = guard.data;

    ExtractedGltfScene scene{};
    scene.stem = SanitizeAsciiName(sourcePath.stem().string(), "Asset", 48);

    std::vector<const cgltf_node*> roots;
    CollectActiveRoots(data, roots);

    std::vector<const cgltf_node*> meshNodes;
    for (const cgltf_node* root : roots) {
        CollectMeshNodes(root, meshNodes);
    }
    if (meshNodes.empty()) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "glTF scene contains no mesh nodes.");
    }

    GltfExtractionState state{};
    state.data = data;
    state.sourceDir = sourcePath.has_parent_path() ? sourcePath.parent_path() : fs::current_path();
    state.stem = scene.stem;
    state.warnings = &outWarnings;
    state.scene = &scene;

    if (meshNodes.size() == 1) {
        scene.isSingleMesh = true;
        const cgltf_node* onlyNode = meshNodes[0];
        float worldMat[16]{};
        cgltf_node_transform_world(onlyNode, worldMat);

        const auto gltfMeshIdx = static_cast<std::uint32_t>(onlyNode->mesh - data->meshes);
        ExtractedMesh mesh{};
        if (const auto r = state.ExtractMesh(*onlyNode->mesh, gltfMeshIdx, worldMat,
                                             HostAssetFormat::kSingleMeshBakedSourceIndex, mesh);
            !r) {
            return r;
        }
        scene.meshes.push_back(std::move(mesh));
        outScene = std::move(scene);
        return Core::RuntimeResult::Success();
    }

    // Multi-node or instanced mesh mode
    scene.isSingleMesh = false;
    std::map<cgltf_size, int> gltfMeshToExtracted;
    std::set<std::string> usedNodeKeys;

    auto allocateNodeKey = [&](const cgltf_node* node, std::size_t ordinal) -> std::string {
        const std::string raw =
            (node->name && node->name[0] != '\0') ? std::string(node->name) : std::string{};
        std::string key;
        key.reserve(std::min<std::size_t>(raw.size() + 2u, 56u));
        for (const char ch : raw) {
            if (key.size() >= 56u) {
                break;
            }
            if (ch >= 'a' && ch <= 'z') {
                key.push_back(ch);
            } else if (ch >= 'A' && ch <= 'Z') {
                key.push_back(static_cast<char>(ch - 'A' + 'a'));
            } else if (ch >= '0' && ch <= '9') {
                key.push_back(ch);
            } else {
                if (!key.empty() && key.back() != '_') {
                    key.push_back('_');
                }
            }
        }
        while (!key.empty() && key.back() == '_') {
            key.pop_back();
        }
        if (key.empty()) {
            key = "node_" + std::to_string(ordinal);
        } else if (key[0] < 'a' || key[0] > 'z') {
            key = ("n_" + key).substr(0, 56u);
        }
        if (usedNodeKeys.insert(key).second) {
            return key;
        }
        for (int suffix = 1;; ++suffix) {
            std::string alt = key.substr(0, 50) + "_" + std::to_string(suffix);
            if (usedNodeKeys.insert(alt).second) {
                return alt;
            }
        }
    };

    std::function<Core::RuntimeResult(const cgltf_node*, const std::string&)> visitNode =
        [&](const cgltf_node* node, const std::string& parentKey) -> Core::RuntimeResult {
        if (!NodeHasMeshInSubtree(node)) {
            return Core::RuntimeResult::Success();
        }
        if (scene.modelNodes.size() >= kMaxModelNodesLimit) {
            return Fail(Core::RuntimeResultCode::CapacityExceeded,
                        "glTF model exceeds maximum 63 nodes per .jetmodel.");
        }

        ExtractedModelNode outNode{};
        outNode.key = allocateNodeKey(node, scene.modelNodes.size());
        outNode.parentKey = parentKey;
        outNode.isMesh = (node->mesh != nullptr);

        if (node->has_matrix) {
            DecomposeMatrixToTrs(node->matrix, outNode.translation, outNode.rotation,
                                 outNode.scale);
        } else {
            if (node->has_translation) {
                outNode.translation = {node->translation[0], node->translation[1],
                                       node->translation[2]};
            }
            if (node->has_rotation) {
                const float qx = node->rotation[0], qy = node->rotation[1], qz = node->rotation[2],
                            qw = node->rotation[3];
                const float len = std::sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
                if (len > 1e-12f && std::isfinite(len)) {
                    outNode.rotation = {qx / len, qy / len, qz / len, qw / len};
                }
            }
            if (node->has_scale) {
                outNode.scale = {node->scale[0], node->scale[1], node->scale[2]};
            }
        }
        for (int c = 0; c < 3; ++c) {
            if (!std::isfinite(outNode.scale[c]) || std::fabs(outNode.scale[c]) < 1e-8f) {
                return Fail(Core::RuntimeResultCode::DataInvalid,
                            "glTF node has zero or non-finite scale.");
            }
        }

        if (node->mesh) {
            const cgltf_size gltfMeshIdx = static_cast<cgltf_size>(node->mesh - data->meshes);
            auto it = gltfMeshToExtracted.find(gltfMeshIdx);
            if (it == gltfMeshToExtracted.end()) {
                ExtractedMesh mesh{};
                if (const auto r =
                        state.ExtractMesh(*node->mesh, static_cast<std::uint32_t>(gltfMeshIdx),
                                          nullptr, static_cast<std::uint32_t>(gltfMeshIdx), mesh);
                    !r) {
                    return r;
                }
                const int extractedIdx = static_cast<int>(scene.meshes.size());
                scene.meshes.push_back(std::move(mesh));
                gltfMeshToExtracted.emplace(gltfMeshIdx, extractedIdx);
                outNode.extractedMeshIndex = extractedIdx;
            } else {
                outNode.extractedMeshIndex = it->second;
            }
        }

        const std::string myKey = outNode.key;
        scene.modelNodes.push_back(std::move(outNode));

        for (cgltf_size i = 0; i < node->children_count; ++i) {
            if (const auto r = visitNode(node->children[i], myKey); !r) {
                return r;
            }
        }
        return Core::RuntimeResult::Success();
    };

    for (const cgltf_node* root : roots) {
        if (const auto r = visitNode(root, "@root"); !r) {
            return r;
        }
    }

    // Enforce <= 64 unique direct dependencies per .jetmodel (unique meshes + unique materials referenced)
    const std::size_t uniqueDirectDeps = scene.meshes.size() + scene.materials.size();
    if (uniqueDirectDeps > kMaxModelDirectDepsLimit) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                    "glTF model exceeds maximum 64 unique direct dependencies per .jetmodel.");
    }

    outScene = std::move(scene);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ExtractGltfSingleMeshByIndex(const fs::path& sourcePath,
                                                 std::uint32_t sourceMeshIndex,
                                                 ExtractedGltfScene& outScene,
                                                 ExtractedMesh& outMesh,
                                                 std::vector<std::string>& outWarnings) {
    if (sourceMeshIndex == HostAssetFormat::kSingleMeshBakedSourceIndex) {
        if (const auto r = ExtractGltfScene(sourcePath, outScene, outWarnings); !r) {
            return r;
        }
        if (!outScene.isSingleMesh || outScene.meshes.empty()) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Source glTF is no longer a single-mesh scene for baked reimport.");
        }
        outMesh = outScene.meshes[0];
        return Core::RuntimeResult::Success();
    }

    CgltfGuard guard{};
    if (const auto r = LoadAndValidateCgltf(sourcePath, guard, outWarnings); !r) {
        return r;
    }
    const cgltf_data* data = guard.data;
    if (sourceMeshIndex >= data->meshes_count) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                    "sourceMeshIndex is out of range for source glTF.");
    }

    ExtractedGltfScene scene{};
    scene.stem = SanitizeAsciiName(sourcePath.stem().string(), "Asset", 48);
    scene.isSingleMesh = false;

    GltfExtractionState state{};
    state.data = data;
    state.sourceDir = sourcePath.has_parent_path() ? sourcePath.parent_path() : fs::current_path();
    state.stem = scene.stem;
    state.warnings = &outWarnings;
    state.scene = &scene;

    if (const auto r = state.ExtractMesh(data->meshes[sourceMeshIndex], sourceMeshIndex, nullptr,
                                         sourceMeshIndex, outMesh);
        !r) {
        return r;
    }
    outScene = std::move(scene);
    return Core::RuntimeResult::Success();
}

std::string SerializeJetModelToml(const Asset::AssetId& modelId, std::string_view modelName,
                                  const std::vector<ExtractedModelNode>& nodes,
                                  const std::vector<std::string>& meshContentPaths) {
    std::ostringstream out;
    out << "format = 'jetmodel'\n";
    out << "version = 1\n";
    out << "assetId = " << FormatTomlString(Asset::ToString(modelId)) << "\n";
    out << "name = " << FormatTomlString(modelName) << "\n";

    for (const auto& node : nodes) {
        out << "\n[[nodes]]\n";
        out << "key = " << FormatTomlString(node.key) << "\n";
        out << "kind = " << (node.isMesh ? "'mesh'" : "'scene'") << "\n";
        out << "parent = " << FormatTomlString(node.parentKey) << "\n";
        if (node.isMesh) {
            out << "mesh = "
                << FormatTomlString(
                       meshContentPaths[static_cast<std::size_t>(node.extractedMeshIndex)])
                << "\n";
            out << "visible = true\n";
        }
        out << "[nodes.transform]\n";
        out << "translation = [ " << FormatTomlFloat(node.translation[0]) << ", "
            << FormatTomlFloat(node.translation[1]) << ", " << FormatTomlFloat(node.translation[2])
            << " ]\n";
        out << "rotation = [ " << FormatTomlFloat(node.rotation[0]) << ", "
            << FormatTomlFloat(node.rotation[1]) << ", " << FormatTomlFloat(node.rotation[2])
            << ", " << FormatTomlFloat(node.rotation[3]) << " ]\n";
        out << "scale = [ " << FormatTomlFloat(node.scale[0]) << ", "
            << FormatTomlFloat(node.scale[1]) << ", " << FormatTomlFloat(node.scale[2]) << " ]\n";
    }
    return out.str();
}

namespace {

struct PlannedImportOutputs final {
    std::vector<std::string> texPaths;
    std::vector<std::string> matPaths;
    std::vector<std::string> meshPaths;
    std::string modelPath;
};

Core::RuntimeResult PlanImportOutputPaths(const ImportOptions& options,
                                          const ExtractedGltfScene& scene,
                                          const std::string& destContentDir,
                                          PlannedImportOutputs& outPlan) {
    const std::string meshDir =
        options.createSubfolders ? JoinContentPath(destContentDir, "Meshes") : destContentDir;
    const std::string matDir =
        options.createSubfolders ? JoinContentPath(destContentDir, "Materials") : destContentDir;
    const std::string texDir =
        options.createSubfolders ? JoinContentPath(destContentDir, "Textures") : destContentDir;
    const auto toFullPath = [&](const std::string& contentPath) -> fs::path {
        return options.projectRoot.empty() ? fs::path(contentPath)
                                           : (options.projectRoot / contentPath);
    };

    std::set<std::string> plannedPaths;
    auto allocateUniquePath = [&](const std::string& dir, const std::string& baseName,
                                  const std::string& ext) -> std::string {
        std::string candidate = JoinContentPath(dir, baseName + ext);
        if (plannedPaths.insert(ToLowerAscii(candidate)).second)
            return candidate;
        for (int suffix = 1;; ++suffix) {
            std::string alt = JoinContentPath(dir, baseName + "_" + std::to_string(suffix) + ext);
            if (plannedPaths.insert(ToLowerAscii(alt)).second)
                return alt;
        }
    };

    outPlan = {};
    outPlan.texPaths.resize(scene.textures.size());
    for (std::size_t i = 0; i < scene.textures.size(); ++i) {
        outPlan.texPaths[i] =
            allocateUniquePath(texDir, "T_" + scene.textures[i].suggestedName, ".jettex");
        if (!HostAssetFormat::IsValidContentTexturePath(outPlan.texPaths[i])) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        "Generated .jettex path is invalid: " + outPlan.texPaths[i]);
        }
    }

    outPlan.matPaths.resize(scene.materials.size());
    for (std::size_t i = 0; i < scene.materials.size(); ++i) {
        outPlan.matPaths[i] =
            allocateUniquePath(matDir, "M_" + scene.materials[i].suggestedName, ".jetmat");
        if (!HostAssetFormat::IsValidContentMaterialPath(outPlan.matPaths[i])) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        "Generated .jetmat path is invalid: " + outPlan.matPaths[i]);
        }
    }

    outPlan.meshPaths.resize(scene.meshes.size());
    if (scene.isSingleMesh) {
        outPlan.meshPaths[0] = allocateUniquePath(meshDir, scene.stem, ".jetmesh");
    } else {
        for (std::size_t i = 0; i < scene.meshes.size(); ++i) {
            outPlan.meshPaths[i] = allocateUniquePath(
                meshDir, scene.stem + "_" + scene.meshes[i].suggestedName, ".jetmesh");
        }
    }
    for (const auto& mp : outPlan.meshPaths) {
        if (!HostAssetFormat::IsValidContentAssetPath(mp, ".jetmesh")) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        "Generated .jetmesh path is invalid: " + mp);
        }
    }

    if (!scene.isSingleMesh) {
        outPlan.modelPath = allocateUniquePath(destContentDir, scene.stem, ".jetmodel");
        if (!HostAssetFormat::IsValidContentAssetPath(outPlan.modelPath, ".jetmodel")) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        "Generated .jetmodel path is invalid: " + outPlan.modelPath);
        }
    }

    for (const auto& p : outPlan.texPaths)
        if (const auto r = CheckOutputCollision(toFullPath(p), p, options.overwrite); !r)
            return r;
    for (const auto& p : outPlan.matPaths)
        if (const auto r = CheckOutputCollision(toFullPath(p), p, options.overwrite); !r)
            return r;
    for (const auto& p : outPlan.meshPaths)
        if (const auto r = CheckOutputCollision(toFullPath(p), p, options.overwrite); !r)
            return r;
    if (!outPlan.modelPath.empty()) {
        if (const auto r = CheckOutputCollision(toFullPath(outPlan.modelPath), outPlan.modelPath,
                                                options.overwrite);
            !r)
            return r;
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult StageAndWriteImportOutputs(const ImportOptions& options,
                                               const ExtractedGltfScene& scene,
                                               const std::string& importSource,
                                               const PlannedImportOutputs& plan,
                                               ImportReport& outReport) {
    struct StagedBinary {
        std::string contentPath;
        std::vector<std::uint8_t> bytes;
    };
    struct StagedText {
        std::string contentPath;
        std::string text;
    };
    const auto toFullPath = [&](const std::string& contentPath) -> fs::path {
        return options.projectRoot.empty() ? fs::path(contentPath)
                                           : (options.projectRoot / contentPath);
    };

    std::vector<StagedBinary> stagedTex;
    stagedTex.reserve(scene.textures.size());
    for (std::size_t i = 0; i < scene.textures.size(); ++i) {
        const auto& srcTex = scene.textures[i];
        BuildJetTexParams params{};
        params.colorSpace = srcTex.colorSpace;
        params.generateMipmaps = true;
        params.filterMode = srcTex.filterMode;
        params.wrapS = srcTex.wrapS;
        params.wrapT = srcTex.wrapT;
        params.importSource = importSource;

        HostAssetFormat::JetTexData texData{};
        std::vector<std::uint8_t> encoded;
        if (const auto r = BuildJetTexFromImageBytes(srcTex.imageBytes, params, texData, encoded);
            !r)
            return r;
        stagedTex.push_back({plan.texPaths[i], std::move(encoded)});
    }

    std::vector<StagedText> stagedMats;
    stagedMats.reserve(scene.materials.size());
    for (std::size_t i = 0; i < scene.materials.size(); ++i) {
        const auto& srcMat = scene.materials[i];
        HostAssetFormat::JetMaterialDesc mat{};
        mat.assetId = GenerateAssetId();
        mat.importSource = importSource;
        mat.masterMaterial = srcMat.masterMaterial;
        mat.alphaMode = srcMat.alphaMode;
        mat.alphaCutoff = srcMat.alphaCutoff;
        mat.doubleSided = srcMat.doubleSided;
        mat.parameters = srcMat.parameters;
        if (srcMat.baseColorTexIndex >= 0)
            mat.textures.baseColorMap =
                plan.texPaths[static_cast<std::size_t>(srcMat.baseColorTexIndex)];
        if (srcMat.metallicRoughnessTexIndex >= 0)
            mat.textures.metallicRoughnessMap =
                plan.texPaths[static_cast<std::size_t>(srcMat.metallicRoughnessTexIndex)];
        if (srcMat.normalTexIndex >= 0)
            mat.textures.normalMap = plan.texPaths[static_cast<std::size_t>(srcMat.normalTexIndex)];
        if (srcMat.occlusionTexIndex >= 0)
            mat.textures.occlusionMap =
                plan.texPaths[static_cast<std::size_t>(srcMat.occlusionTexIndex)];
        if (srcMat.emissiveTexIndex >= 0)
            mat.textures.emissiveMap =
                plan.texPaths[static_cast<std::size_t>(srcMat.emissiveTexIndex)];

        std::string tomlText;
        if (const auto r = HostAssetFormat::SerializeJetMaterialToml(mat, tomlText); !r)
            return r;
        stagedMats.push_back({plan.matPaths[i], std::move(tomlText)});
    }

    std::vector<StagedBinary> stagedMeshes;
    stagedMeshes.reserve(scene.meshes.size());
    for (std::size_t i = 0; i < scene.meshes.size(); ++i) {
        const auto& srcMesh = scene.meshes[i];
        HostAssetFormat::JetMeshData mesh{};
        mesh.assetId = GenerateAssetId();
        mesh.flags = 0;
        mesh.sourceMeshIndex = srcMesh.sourceMeshIndex;
        mesh.boundsMin = srcMesh.boundsMin;
        mesh.boundsMax = srcMesh.boundsMax;
        mesh.indexStride = srcMesh.indexStride;
        mesh.importSource = importSource;
        mesh.slots.reserve(srcMesh.slots.size());
        for (const auto& slot : srcMesh.slots) {
            mesh.slots.push_back(
                {slot.slotKey, plan.matPaths[static_cast<std::size_t>(slot.materialIndex)]});
        }
        mesh.sections = srcMesh.sections;
        mesh.vertices = srcMesh.vertices;
        mesh.indices = srcMesh.indices;

        std::vector<std::uint8_t> encoded;
        if (const auto r = HostAssetFormat::EncodeJetMesh(mesh, encoded); !r)
            return r;
        stagedMeshes.push_back({plan.meshPaths[i], std::move(encoded)});
    }

    std::string stagedModelToml;
    if (!plan.modelPath.empty()) {
        const Asset::AssetId modelId = GenerateAssetId();
        stagedModelToml =
            SerializeJetModelToml(modelId, scene.stem, scene.modelNodes, plan.meshPaths);
    }

    for (const auto& item : stagedTex) {
        if (const auto r = WriteFileBytes(toFullPath(item.contentPath), item.bytes); !r)
            return r;
        outReport.emittedAssets.push_back(item.contentPath);
    }
    for (const auto& item : stagedMats) {
        if (const auto r = WriteFileText(toFullPath(item.contentPath), item.text); !r)
            return r;
        outReport.emittedAssets.push_back(item.contentPath);
    }
    for (const auto& item : stagedMeshes) {
        if (const auto r = WriteFileBytes(toFullPath(item.contentPath), item.bytes); !r)
            return r;
        outReport.emittedAssets.push_back(item.contentPath);
    }
    if (!plan.modelPath.empty()) {
        if (const auto r = WriteFileText(toFullPath(plan.modelPath), stagedModelToml); !r)
            return r;
        outReport.emittedAssets.push_back(plan.modelPath);
        outReport.primaryAssetPath = plan.modelPath;
    } else {
        outReport.primaryAssetPath = plan.meshPaths[0];
    }
    return Core::RuntimeResult::Success();
}

} // namespace

Core::RuntimeResult ImportGltf(const ImportOptions& options, ImportReport& outReport) {
    std::string destContentDir;
    if (const auto r = NormalizeContentDir(options.destContentDir, destContentDir); !r)
        return r;
    std::string importSource;
    if (const auto r =
            MakeImportSourceString(options.sourcePath, options.projectRoot, importSource);
        !r)
        return r;

    ExtractedGltfScene scene{};
    if (const auto r = ExtractGltfScene(options.sourcePath, scene, outReport.warnings); !r)
        return r;

    PlannedImportOutputs plan{};
    if (const auto r = PlanImportOutputPaths(options, scene, destContentDir, plan); !r)
        return r;
    return StageAndWriteImportOutputs(options, scene, importSource, plan, outReport);
}

} // namespace JetEngine::AssetCooker
