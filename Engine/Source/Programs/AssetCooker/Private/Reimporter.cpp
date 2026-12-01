#include "Reimporter.h"

#include "EnvImporter.h"
#include "GltfImporter.h"
#include "HostAssetPaths.h"
#include "ImageImporter.h"
#include "JetMaterialFormat.h"
#include "JetMeshCodec.h"
#include "JetTexCodec.h"
#include "MaterialTomlParser.h"

#include <map>
#include <set>
#include <string>

namespace JetEngine::AssetCooker {

namespace fs = std::filesystem;

namespace {

fs::path ResolveProjectAssetPath(const fs::path& projectRoot, std::string_view contentPath) {
    return projectRoot.empty() ? fs::path(contentPath) : (projectRoot / fs::path(contentPath));
}

std::string ParentContentDir(std::string_view contentPath) {
    const std::size_t slash = contentPath.rfind('/');
    if (slash == std::string_view::npos) {
        return "Content";
    }
    return std::string(contentPath.substr(0, slash));
}

std::string ResolveSiblingAssetDir(std::string_view meshDir, std::string_view subFolderName) {
    // If meshes are under ".../Meshes", place sibling Materials/Textures under ".../<subFolderName>".
    const std::string suffix = "/Meshes";
    if (meshDir.size() > suffix.size() &&
        meshDir.substr(meshDir.size() - suffix.size()) == suffix) {
        return std::string(meshDir.substr(0, meshDir.size() - suffix.size())) + "/" +
               std::string(subFolderName);
    }
    return std::string(meshDir);
}

Core::RuntimeResult
EnsureTextureForNewMaterial(const ExtractedTexture& srcTex, const fs::path& projectRoot,
                            std::string_view texDir, std::string_view importSource,
                            ReimportReport& outReport, std::string& outContentPath) {
    const std::string base = "T_" + srcTex.suggestedName;
    std::string candidate = JoinContentPath(texDir, base + ".jettex");
    std::error_code ec;
    for (int suffix = 0;; ++suffix) {
        if (suffix > 0) {
            candidate = JoinContentPath(texDir, base + "_" + std::to_string(suffix) + ".jettex");
        }
        if (!HostAssetFormat::IsValidContentTexturePath(candidate)) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        "Generated texture path is invalid: " + candidate);
        }
        const fs::path fullPath = ResolveProjectAssetPath(projectRoot, candidate);
        if (!fs::exists(fullPath, ec)) {
            BuildJetTexParams params{};
            params.colorSpace = srcTex.colorSpace;
            params.generateMipmaps = true;
            params.filterMode = srcTex.filterMode;
            params.wrapS = srcTex.wrapS;
            params.wrapT = srcTex.wrapT;
            params.importSource = std::string(importSource);

            HostAssetFormat::JetTexData texData{};
            std::vector<std::uint8_t> encoded;
            if (const auto r =
                    BuildJetTexFromImageBytes(srcTex.imageBytes, params, texData, encoded);
                !r) {
                return r;
            }
            if (const auto r = WriteFileBytes(fullPath, encoded); !r) {
                return r;
            }
            outReport.createdAssets.push_back(candidate);
            outContentPath = candidate;
            return Core::RuntimeResult::Success();
        }
        // Reuse existing texture only if it decodes cleanly with a matching colorSpace.
        std::vector<std::uint8_t> existingBytes;
        HostAssetFormat::JetTexData existingTex{};
        if (ReadFileBytes(fullPath, existingBytes) &&
            HostAssetFormat::DecodeJetTex({existingBytes.data(), existingBytes.size()},
                                          existingTex) &&
            existingTex.colorSpace == srcTex.colorSpace) {
            outContentPath = candidate;
            return Core::RuntimeResult::Success();
        }
    }
}

Core::RuntimeResult CreateNewMaterialForSlot(const ExtractedGltfScene& scene, int materialIndex,
                                             const fs::path& projectRoot, std::string_view matDir,
                                             std::string_view texDir, std::string_view importSource,
                                             ReimportReport& outReport,
                                             std::string& outMatContentPath) {
    const auto& srcMat = scene.materials[static_cast<std::size_t>(materialIndex)];
    const std::string base = "M_" + srcMat.suggestedName;
    std::string candidate = JoinContentPath(matDir, base + ".jetmat");
    std::error_code ec;
    if (fs::exists(ResolveProjectAssetPath(projectRoot, candidate), ec)) {
        for (int suffix = 1;; ++suffix) {
            std::string alt =
                JoinContentPath(matDir, base + "_" + std::to_string(suffix) + ".jetmat");
            if (!fs::exists(ResolveProjectAssetPath(projectRoot, alt), ec)) {
                candidate = std::move(alt);
                break;
            }
        }
    }
    if (!HostAssetFormat::IsValidContentMaterialPath(candidate)) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Generated material path is invalid: " + candidate);
    }

    HostAssetFormat::JetMaterialDesc mat{};
    mat.assetId = GenerateAssetId();
    mat.importSource = std::string(importSource);
    mat.masterMaterial = srcMat.masterMaterial;
    mat.alphaMode = srcMat.alphaMode;
    mat.alphaCutoff = srcMat.alphaCutoff;
    mat.doubleSided = srcMat.doubleSided;
    mat.parameters = srcMat.parameters;

    auto bindTex = [&](int texIdx, std::string& destField) -> Core::RuntimeResult {
        if (texIdx < 0) {
            return Core::RuntimeResult::Success();
        }
        return EnsureTextureForNewMaterial(scene.textures[static_cast<std::size_t>(texIdx)],
                                           projectRoot, texDir, importSource, outReport, destField);
    };
    if (const auto r = bindTex(srcMat.baseColorTexIndex, mat.textures.baseColorMap); !r)
        return r;
    if (const auto r = bindTex(srcMat.metallicRoughnessTexIndex, mat.textures.metallicRoughnessMap);
        !r)
        return r;
    if (const auto r = bindTex(srcMat.normalTexIndex, mat.textures.normalMap); !r)
        return r;
    if (const auto r = bindTex(srcMat.occlusionTexIndex, mat.textures.occlusionMap); !r)
        return r;
    if (const auto r = bindTex(srcMat.emissiveTexIndex, mat.textures.emissiveMap); !r)
        return r;

    std::string tomlText;
    if (const auto r = HostAssetFormat::SerializeJetMaterialToml(mat, tomlText); !r) {
        return r;
    }
    if (const auto r = WriteFileText(ResolveProjectAssetPath(projectRoot, candidate), tomlText);
        !r) {
        return r;
    }
    outReport.createdAssets.push_back(candidate);
    outMatContentPath = candidate;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ReimportTextureFile(const ReimportOptions& options,
                                        const std::string& assetContentPath,
                                        ReimportReport& outReport) {
    const fs::path fullAssetPath = ResolveProjectAssetPath(options.projectRoot, assetContentPath);
    std::vector<std::uint8_t> existingBytes;
    if (const auto r = ReadFileBytes(fullAssetPath, existingBytes); !r) {
        return r;
    }
    HostAssetFormat::JetTexData existing{};
    if (const auto r =
            HostAssetFormat::DecodeJetTex({existingBytes.data(), existingBytes.size()}, existing);
        !r) {
        return r;
    }

    fs::path sourcePath = options.sourceOverride;
    std::string importSource = existing.importSource;
    if (sourcePath.empty()) {
        if (existing.importSource.empty()) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        ".jettex has empty importSource; pass --source <file>.");
        }
        sourcePath = ResolveImportSourcePath(existing.importSource, options.projectRoot);
    } else {
        if (const auto r = MakeImportSourceString(sourcePath, options.projectRoot, importSource);
            !r) {
            return r;
        }
    }

    if (!IsSupportedImageExtension(sourcePath)) {
        if (IsSupportedGltfExtension(sourcePath)) {
            return Fail(
                Core::RuntimeResultCode::Unsupported,
                "Texture was imported from a glTF/GLB container; pass --source <file.png|jpg> to reimport its image payload.");
        }
        return Fail(Core::RuntimeResultCode::Unsupported,
                    "Texture reimport requires a .png or .jpg source file.");
    }

    std::vector<std::uint8_t> newImageBytes;
    if (const auto r = ReadFileBytes(sourcePath, newImageBytes); !r) {
        return r;
    }

    // Preserve assetId, colorSpace, generateMipmaps, filterMode, wrapS, wrapT
    BuildJetTexParams params{};
    params.assetId = existing.assetId;
    params.colorSpace = existing.colorSpace;
    params.generateMipmaps = existing.generateMipmaps;
    params.filterMode = existing.filterMode;
    params.wrapS = existing.wrapS;
    params.wrapT = existing.wrapT;
    params.importSource = importSource;

    HostAssetFormat::JetTexData updated{};
    std::vector<std::uint8_t> encoded;
    if (const auto r = BuildJetTexFromImageBytes(newImageBytes, params, updated, encoded); !r) {
        return r;
    }
    if (const auto r = WriteFileBytes(fullAssetPath, encoded); !r) {
        return r;
    }
    outReport.updatedAssets.push_back(assetContentPath);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult WriteReimportedMesh(const fs::path& projectRoot,
                                        const std::string& meshContentPath,
                                        const HostAssetFormat::JetMeshData& existing,
                                        const ExtractedGltfScene& scene,
                                        const ExtractedMesh& extractedMesh,
                                        std::string_view importSource, ReimportReport& outReport) {
    std::map<std::string, std::string> existingSlotBindings;
    for (const auto& slot : existing.slots) {
        existingSlotBindings[slot.slotKey] = slot.defaultMaterialPath;
    }

    const std::string meshDir = ParentContentDir(meshContentPath);
    const std::string matDir = ResolveSiblingAssetDir(meshDir, "Materials");
    const std::string texDir = ResolveSiblingAssetDir(meshDir, "Textures");

    HostAssetFormat::JetMeshData updated{};
    updated.assetId = existing.assetId;
    updated.flags = existing.flags;
    updated.sourceMeshIndex = existing.sourceMeshIndex;
    updated.boundsMin = extractedMesh.boundsMin;
    updated.boundsMax = extractedMesh.boundsMax;
    updated.indexStride = extractedMesh.indexStride;
    updated.importSource = std::string(importSource);
    updated.sections = extractedMesh.sections;
    updated.vertices = extractedMesh.vertices;
    updated.indices = extractedMesh.indices;
    updated.slots.reserve(extractedMesh.slots.size());

    for (const auto& slot : extractedMesh.slots) {
        auto it = existingSlotBindings.find(slot.slotKey);
        if (it != existingSlotBindings.end()) {
            // Preserve existing slot binding and do not touch the existing .jetmat file.
            updated.slots.push_back({slot.slotKey, it->second});
        } else {
            // Brand-new slot: create a new .jetmat file (and any missing textures).
            std::string newMatPath;
            if (const auto r =
                    CreateNewMaterialForSlot(scene, slot.materialIndex, projectRoot, matDir, texDir,
                                             importSource, outReport, newMatPath);
                !r) {
                return r;
            }
            updated.slots.push_back({slot.slotKey, std::move(newMatPath)});
        }
    }

    std::vector<std::uint8_t> encoded;
    if (const auto r = HostAssetFormat::EncodeJetMesh(updated, encoded); !r) {
        return r;
    }
    if (const auto r =
            WriteFileBytes(ResolveProjectAssetPath(projectRoot, meshContentPath), encoded);
        !r) {
        return r;
    }
    outReport.updatedAssets.push_back(meshContentPath);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ReimportMeshFile(const ReimportOptions& options,
                                     const std::string& assetContentPath,
                                     ReimportReport& outReport) {
    const fs::path fullAssetPath = ResolveProjectAssetPath(options.projectRoot, assetContentPath);
    std::vector<std::uint8_t> existingBytes;
    if (const auto r = ReadFileBytes(fullAssetPath, existingBytes); !r) {
        return r;
    }
    HostAssetFormat::JetMeshData existing{};
    if (const auto r =
            HostAssetFormat::DecodeJetMesh({existingBytes.data(), existingBytes.size()}, existing);
        !r) {
        return r;
    }

    fs::path sourcePath = options.sourceOverride;
    std::string importSource = existing.importSource;
    if (sourcePath.empty()) {
        if (existing.importSource.empty()) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        ".jetmesh has empty importSource; pass --source <file>.");
        }
        sourcePath = ResolveImportSourcePath(existing.importSource, options.projectRoot);
    } else {
        if (const auto r = MakeImportSourceString(sourcePath, options.projectRoot, importSource);
            !r) {
            return r;
        }
    }

    ExtractedGltfScene scene{};
    ExtractedMesh extractedMesh{};
    if (const auto r = ExtractGltfSingleMeshByIndex(sourcePath, existing.sourceMeshIndex, scene,
                                                    extractedMesh, outReport.warnings);
        !r) {
        return r;
    }

    return WriteReimportedMesh(options.projectRoot, assetContentPath, existing, scene,
                               extractedMesh, importSource, outReport);
}

Core::RuntimeResult ReimportModelFile(const ReimportOptions& options,
                                      const std::string& assetContentPath,
                                      ReimportReport& outReport) {
    const fs::path fullModelPath = ResolveProjectAssetPath(options.projectRoot, assetContentPath);
    std::string modelText;
    if (const auto r = ReadFileText(fullModelPath, modelText); !r) {
        return r;
    }
    ParsedModelMeta meta{};
    if (const auto r = ParseJetModelMeta(modelText, meta); !r) {
        return r;
    }

    // Load existing referenced meshes to map sourceMeshIndex -> (contentPath, JetMeshData)
    std::map<std::uint32_t, std::pair<std::string, HostAssetFormat::JetMeshData>>
        existingBySourceIndex;
    std::string inferredImportSource;
    for (const auto& meshPath : meta.meshPaths) {
        std::vector<std::uint8_t> bytes;
        if (const auto r =
                ReadFileBytes(ResolveProjectAssetPath(options.projectRoot, meshPath), bytes);
            !r) {
            return r;
        }
        HostAssetFormat::JetMeshData mesh{};
        if (const auto r = HostAssetFormat::DecodeJetMesh({bytes.data(), bytes.size()}, mesh); !r) {
            return r;
        }
        if (inferredImportSource.empty() && !mesh.importSource.empty()) {
            inferredImportSource = mesh.importSource;
        }
        existingBySourceIndex[mesh.sourceMeshIndex] = {meshPath, std::move(mesh)};
    }

    fs::path sourcePath = options.sourceOverride;
    std::string importSource = inferredImportSource;
    if (sourcePath.empty()) {
        if (inferredImportSource.empty()) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        "Cannot infer glTF importSource for .jetmodel; pass --source <file>.");
        }
        sourcePath = ResolveImportSourcePath(inferredImportSource, options.projectRoot);
    } else {
        if (const auto r = MakeImportSourceString(sourcePath, options.projectRoot, importSource);
            !r) {
            return r;
        }
    }

    ExtractedGltfScene scene{};
    if (const auto r = ExtractGltfScene(sourcePath, scene, outReport.warnings); !r) {
        return r;
    }
    if (scene.isSingleMesh) {
        return Fail(
            Core::RuntimeResultCode::DataInvalid,
            "Source glTF is now a single-mesh asset and cannot reimport into a multi-node .jetmodel.");
    }

    const std::string modelDir = ParentContentDir(assetContentPath);
    const std::string meshDir =
        !meta.meshPaths.empty() ? ParentContentDir(meta.meshPaths[0]) : modelDir;
    const std::string matDir = ResolveSiblingAssetDir(meshDir, "Materials");
    const std::string texDir = ResolveSiblingAssetDir(meshDir, "Textures");

    // Track known slot bindings from existing meshes and newly created materials in this pass
    // so new meshes added via --update-model share materials instead of creating duplicates.
    std::map<std::string, std::string> knownSlotBindings;
    for (const auto& [_, pair] : existingBySourceIndex) {
        for (const auto& slot : pair.second.slots) {
            knownSlotBindings.emplace(slot.slotKey, slot.defaultMaterialPath);
        }
    }
    std::map<int, std::string> resolvedNewMaterials;

    std::vector<std::string> resolvedMeshPaths(scene.meshes.size());
    for (std::size_t i = 0; i < scene.meshes.size(); ++i) {
        const auto& srcMesh = scene.meshes[i];
        auto it = existingBySourceIndex.find(srcMesh.sourceMeshIndex);
        if (it != existingBySourceIndex.end()) {
            resolvedMeshPaths[i] = it->second.first;
            if (const auto r =
                    WriteReimportedMesh(options.projectRoot, it->second.first, it->second.second,
                                        scene, srcMesh, importSource, outReport);
                !r) {
                return r;
            }
        } else if (options.updateModel) {
            // Create new .jetmesh for newly added mesh in glTF when --update-model is enabled
            const std::string base = scene.stem + "_" + srcMesh.suggestedName;
            std::string candidate = JoinContentPath(meshDir, base + ".jetmesh");
            std::error_code ec;
            if (fs::exists(ResolveProjectAssetPath(options.projectRoot, candidate), ec)) {
                for (int suffix = 1;; ++suffix) {
                    std::string alt =
                        JoinContentPath(meshDir, base + "_" + std::to_string(suffix) + ".jetmesh");
                    if (!fs::exists(ResolveProjectAssetPath(options.projectRoot, alt), ec)) {
                        candidate = std::move(alt);
                        break;
                    }
                }
            }
            if (!HostAssetFormat::IsValidContentAssetPath(candidate, ".jetmesh")) {
                return Fail(Core::RuntimeResultCode::InvalidArgument,
                            "Generated .jetmesh path is invalid: " + candidate);
            }

            HostAssetFormat::JetMeshData newMesh{};
            newMesh.assetId = GenerateAssetId();
            newMesh.flags = 0;
            newMesh.sourceMeshIndex = srcMesh.sourceMeshIndex;
            newMesh.boundsMin = srcMesh.boundsMin;
            newMesh.boundsMax = srcMesh.boundsMax;
            newMesh.indexStride = srcMesh.indexStride;
            newMesh.importSource = importSource;
            newMesh.sections = srcMesh.sections;
            newMesh.vertices = srcMesh.vertices;
            newMesh.indices = srcMesh.indices;
            for (const auto& slot : srcMesh.slots) {
                std::string matPath;
                if (const auto createdIt = resolvedNewMaterials.find(slot.materialIndex);
                    createdIt != resolvedNewMaterials.end()) {
                    matPath = createdIt->second;
                } else if (const auto existingSlotIt = knownSlotBindings.find(slot.slotKey);
                           existingSlotIt != knownSlotBindings.end()) {
                    matPath = existingSlotIt->second;
                    resolvedNewMaterials.emplace(slot.materialIndex, matPath);
                } else {
                    if (const auto r = CreateNewMaterialForSlot(scene, slot.materialIndex,
                                                                options.projectRoot, matDir, texDir,
                                                                importSource, outReport, matPath);
                        !r) {
                        return r;
                    }
                    resolvedNewMaterials.emplace(slot.materialIndex, matPath);
                    knownSlotBindings.emplace(slot.slotKey, matPath);
                }
                newMesh.slots.push_back({slot.slotKey, std::move(matPath)});
            }

            std::vector<std::uint8_t> encoded;
            if (const auto r = HostAssetFormat::EncodeJetMesh(newMesh, encoded); !r) {
                return r;
            }
            if (const auto r = WriteFileBytes(
                    ResolveProjectAssetPath(options.projectRoot, candidate), encoded);
                !r) {
                return r;
            }
            outReport.createdAssets.push_back(candidate);
            resolvedMeshPaths[i] = candidate;
        }
    }

    if (options.updateModel) {
        const std::string updatedToml =
            SerializeJetModelToml(meta.assetId, meta.name, scene.modelNodes, resolvedMeshPaths);
        if (const auto r = WriteFileText(fullModelPath, updatedToml); !r) {
            return r;
        }
        outReport.updatedAssets.push_back(assetContentPath);
    }

    return Core::RuntimeResult::Success();
}

} // namespace

Core::RuntimeResult ReimportAsset(const ReimportOptions& options, ReimportReport& outReport) {
    std::string assetContentPath;
    if (const auto r = NormalizeContentAssetPath(options.assetContentPath, assetContentPath); !r) {
        return r;
    }

    const std::string ext = ToLowerAscii(fs::path(assetContentPath).extension().string());
    if (ext == ".jettex") {
        return ReimportTextureFile(options, assetContentPath, outReport);
    }
    if (ext == ".jetmesh") {
        return ReimportMeshFile(options, assetContentPath, outReport);
    }
    if (ext == ".jetmodel") {
        return ReimportModelFile(options, assetContentPath, outReport);
    }
    if (ext == ".jetenv") {
        return ReimportEnvironmentFile(options, assetContentPath, outReport);
    }
    return Fail(Core::RuntimeResultCode::Unsupported,
                "Reimport supports .jettex, .jetmesh, .jetmodel, and .jetenv assets (got '" + ext +
                    "').");
}

} // namespace JetEngine::AssetCooker
