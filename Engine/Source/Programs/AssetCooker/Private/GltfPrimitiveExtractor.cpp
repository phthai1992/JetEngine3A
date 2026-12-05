#include "GltfPrimitiveExtractor.h"

#include "GltfImportUtils.h"
#include "HostAssetPaths.h"
#include "ImageImporter.h"
#include "cgltf.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace JetEngine::AssetCooker::Detail {

namespace fs = std::filesystem;

namespace {

struct PrimitiveBucket final {
    int materialIndex = -1;
    std::string slotKey;
    std::vector<HostAssetFormat::JetMeshVertex> vertices;
    std::vector<std::uint32_t> indices;
};

struct BakeTransform final {
    const float* matrix = nullptr;
    float det = 1.0f;
    Vec3 invTransCol0{1.0f, 0.0f, 0.0f};
    Vec3 invTransCol1{0.0f, 1.0f, 0.0f};
    Vec3 invTransCol2{0.0f, 0.0f, 1.0f};
};

struct PrimitiveAccessors final {
    const cgltf_accessor* pos = nullptr;
    const cgltf_accessor* norm = nullptr;
    const cgltf_accessor* uv0 = nullptr;
    const cgltf_accessor* tang = nullptr;
};

Core::RuntimeResult ExtractPrimitiveTriangles(const cgltf_primitive& prim,
                                              GltfExtractionState& state,
                                              PrimitiveAccessors& outAcc,
                                              std::vector<std::uint32_t>& outTriIndices) {
    outAcc = {};
    outTriIndices.clear();
    for (cgltf_size a = 0; a < prim.attributes_count; ++a) {
        const cgltf_attribute& attr = prim.attributes[a];
        if (attr.type == cgltf_attribute_type_position) {
            outAcc.pos = attr.data;
        } else if (attr.type == cgltf_attribute_type_normal) {
            outAcc.norm = attr.data;
        } else if (attr.type == cgltf_attribute_type_texcoord) {
            if (attr.index == 0) {
                outAcc.uv0 = attr.data;
            } else {
                state.WarnOnce("Ignoring TEXCOORD_1+ attributes.");
            }
        } else if (attr.type == cgltf_attribute_type_tangent) {
            outAcc.tang = attr.data;
        } else if (attr.type == cgltf_attribute_type_color) {
            state.WarnOnce("Ignoring COLOR_0 attributes.");
        }
    }
    if (!outAcc.pos || outAcc.pos->count == 0) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "glTF mesh primitive is missing POSITION attribute.");
    }
    if (outAcc.pos->count > HostAssetFormat::kMaxJetMeshVertices) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                    "glTF primitive vertex count exceeds maximum mesh vertex limit.");
    }
    const std::size_t vCount = static_cast<std::size_t>(outAcc.pos->count);

    std::vector<std::uint32_t> rawIndices;
    if (prim.indices) {
        if (prim.indices->count > HostAssetFormat::kMaxJetMeshIndices) {
            return Fail(Core::RuntimeResultCode::CapacityExceeded,
                        "glTF primitive index count exceeds maximum mesh index limit.");
        }
        rawIndices.resize(static_cast<std::size_t>(prim.indices->count));
        for (cgltf_size i = 0; i < prim.indices->count; ++i) {
            const cgltf_size idx = cgltf_accessor_read_index(prim.indices, i);
            if (idx >= outAcc.pos->count) {
                return Fail(Core::RuntimeResultCode::DataInvalid,
                            "glTF primitive index out of bounds.");
            }
            rawIndices[static_cast<std::size_t>(i)] = static_cast<std::uint32_t>(idx);
        }
    } else {
        rawIndices.resize(vCount);
        for (std::size_t i = 0; i < vCount; ++i) {
            rawIndices[i] = static_cast<std::uint32_t>(i);
        }
    }

    if (prim.type == cgltf_primitive_type_triangles) {
        const std::size_t triCount = rawIndices.size() / 3;
        outTriIndices.reserve(triCount * 3);
        for (std::size_t i = 0; i < triCount * 3; ++i) {
            outTriIndices.push_back(rawIndices[i]);
        }
    } else if (prim.type == cgltf_primitive_type_triangle_strip && rawIndices.size() >= 3) {
        if ((rawIndices.size() - 2) * 3 > HostAssetFormat::kMaxJetMeshIndices) {
            return Fail(Core::RuntimeResultCode::CapacityExceeded,
                        "Expanded triangle strip exceeds maximum mesh index limit.");
        }
        outTriIndices.reserve((rawIndices.size() - 2) * 3);
        for (std::size_t i = 0; i + 2 < rawIndices.size(); ++i) {
            const std::uint32_t a = rawIndices[i];
            const std::uint32_t b = (i % 2 == 0) ? rawIndices[i + 1] : rawIndices[i + 2];
            const std::uint32_t c = (i % 2 == 0) ? rawIndices[i + 2] : rawIndices[i + 1];
            if (a == b || b == c || c == a)
                continue;
            outTriIndices.push_back(a);
            outTriIndices.push_back(b);
            outTriIndices.push_back(c);
        }
    } else if (prim.type == cgltf_primitive_type_triangle_fan && rawIndices.size() >= 3) {
        if ((rawIndices.size() - 2) * 3 > HostAssetFormat::kMaxJetMeshIndices) {
            return Fail(Core::RuntimeResultCode::CapacityExceeded,
                        "Expanded triangle fan exceeds maximum mesh index limit.");
        }
        outTriIndices.reserve((rawIndices.size() - 2) * 3);
        for (std::size_t i = 1; i + 1 < rawIndices.size(); ++i) {
            const std::uint32_t a = rawIndices[0];
            const std::uint32_t b = rawIndices[i];
            const std::uint32_t c = rawIndices[i + 1];
            if (a == b || b == c || c == a)
                continue;
            outTriIndices.push_back(a);
            outTriIndices.push_back(b);
            outTriIndices.push_back(c);
        }
    }
    if (outTriIndices.size() > HostAssetFormat::kMaxJetMeshIndices) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                    "glTF primitive triangle index count exceeds maximum mesh index limit.");
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult BuildPrimitiveVertices(const PrimitiveAccessors& acc, const BakeTransform& bake,
                                           std::vector<HostAssetFormat::JetMeshVertex>& verts,
                                           std::vector<std::uint32_t>& triIndices) {
    const std::size_t vCount = static_cast<std::size_t>(acc.pos->count);
    verts.resize(vCount);
    for (std::size_t i = 0; i < vCount; ++i) {
        float pos[3] = {0.0f, 0.0f, 0.0f};
        if (!cgltf_accessor_read_float(acc.pos, i, pos, 3) || !IsFinite3(pos)) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "glTF POSITION attribute contains non-finite value.");
        }
        verts[i].position = {pos[0], pos[1], pos[2]};

        if (acc.norm && i < static_cast<std::size_t>(acc.norm->count)) {
            float nrm[3] = {0.0f, 1.0f, 0.0f};
            if (!cgltf_accessor_read_float(acc.norm, i, nrm, 3) || !IsFinite3(nrm)) {
                return Fail(Core::RuntimeResultCode::DataInvalid,
                            "glTF NORMAL attribute contains non-finite value.");
            }
            const Vec3 nn = NormalizeOr({nrm[0], nrm[1], nrm[2]}, {0.0f, 1.0f, 0.0f});
            verts[i].normal = {nn.x, nn.y, nn.z};
        }

        if (acc.uv0 && i < static_cast<std::size_t>(acc.uv0->count)) {
            float uv[2] = {0.0f, 0.0f};
            if (!cgltf_accessor_read_float(acc.uv0, i, uv, 2) || !IsFinite2(uv)) {
                return Fail(Core::RuntimeResultCode::DataInvalid,
                            "glTF TEXCOORD_0 attribute contains non-finite value.");
            }
            verts[i].uv = {uv[0], uv[1]};
        } else {
            verts[i].uv = {0.0f, 0.0f};
        }

        if (acc.tang && i < static_cast<std::size_t>(acc.tang->count)) {
            float tan[4] = {1.0f, 0.0f, 0.0f, 1.0f};
            if (!cgltf_accessor_read_float(acc.tang, i, tan, 4) || !IsFinite4(tan)) {
                return Fail(Core::RuntimeResultCode::DataInvalid,
                            "glTF TANGENT attribute contains non-finite value.");
            }
            const Vec3 tt = NormalizeOr({tan[0], tan[1], tan[2]}, {1.0f, 0.0f, 0.0f});
            verts[i].tangent = {tt.x, tt.y, tt.z, (tan[3] < 0.0f) ? -1.0f : 1.0f};
        }
    }

    if (!acc.norm) {
        std::vector<Vec3> accum(vCount, {0.0f, 0.0f, 0.0f});
        for (std::size_t t = 0; t + 2 < triIndices.size(); t += 3) {
            const std::uint32_t i0 = triIndices[t];
            const std::uint32_t i1 = triIndices[t + 1];
            const std::uint32_t i2 = triIndices[t + 2];
            const Vec3 p0{verts[i0].position[0], verts[i0].position[1], verts[i0].position[2]};
            const Vec3 p1{verts[i1].position[0], verts[i1].position[1], verts[i1].position[2]};
            const Vec3 p2{verts[i2].position[0], verts[i2].position[1], verts[i2].position[2]};
            const Vec3 fn = Cross(Sub(p1, p0), Sub(p2, p0));
            accum[i0] = Add(accum[i0], fn);
            accum[i1] = Add(accum[i1], fn);
            accum[i2] = Add(accum[i2], fn);
        }
        for (std::size_t i = 0; i < vCount; ++i) {
            const Vec3 nn = NormalizeOr(accum[i], {0.0f, 1.0f, 0.0f});
            verts[i].normal = {nn.x, nn.y, nn.z};
        }
    }

    if (bake.matrix) {
        const float* m = bake.matrix;
        for (auto& v : verts) {
            const float x = v.position[0], y = v.position[1], z = v.position[2];
            v.position[0] = m[0] * x + m[4] * y + m[8] * z + m[12];
            v.position[1] = m[1] * x + m[5] * y + m[9] * z + m[13];
            v.position[2] = m[2] * x + m[6] * y + m[10] * z + m[14];

            const Vec3 n{v.normal[0], v.normal[1], v.normal[2]};
            const Vec3 nt = Add(Add(Scale(bake.invTransCol0, n.x), Scale(bake.invTransCol1, n.y)),
                                Scale(bake.invTransCol2, n.z));
            const Vec3 nn = NormalizeOr(nt, {0.0f, 1.0f, 0.0f});
            v.normal = {nn.x, nn.y, nn.z};
        }
        if (bake.det < 0.0f) {
            for (std::size_t t = 0; t + 2 < triIndices.size(); t += 3) {
                std::swap(triIndices[t + 1], triIndices[t + 2]);
            }
        }
    }

    if ((!acc.tang) || (bake.matrix != nullptr)) {
        if (acc.uv0) {
            ComputeMikkTangents(verts, triIndices);
        } else {
            for (auto& v : verts) {
                v.tangent = OrthogonalTangent({v.normal[0], v.normal[1], v.normal[2]});
            }
        }
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult AssembleExtractedMesh(const std::string& stem, const cgltf_mesh& gltfMesh,
                                          std::uint32_t gltfMeshIndex,
                                          std::uint32_t outputSourceMeshIndex,
                                          std::map<int, PrimitiveBucket>& bucketsByMat,
                                          ExtractedMesh& outMesh) {
    if (bucketsByMat.size() > HostAssetFormat::kMaxJetMeshSlots) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                    "glTF mesh exceeds maximum 32 material slots/sections per .jetmesh.");
    }
    std::vector<PrimitiveBucket*> sortedBuckets;
    sortedBuckets.reserve(bucketsByMat.size());
    std::set<std::string> usedSlotKeys;
    for (auto& kv : bucketsByMat) {
        std::string candidate = kv.second.slotKey;
        if (!HostAssetFormat::IsValidJetMeshSlotKey(candidate)) {
            candidate = "slot_" + std::to_string(kv.second.materialIndex);
        }
        if (!usedSlotKeys.insert(candidate).second) {
            for (int suffix = 1;; ++suffix) {
                std::string alt = candidate.substr(0, 56) + "_" + std::to_string(suffix);
                if (usedSlotKeys.insert(alt).second) {
                    candidate = std::move(alt);
                    break;
                }
            }
        }
        kv.second.slotKey = std::move(candidate);
        sortedBuckets.push_back(&kv.second);
    }
    std::sort(sortedBuckets.begin(), sortedBuckets.end(),
              [](const PrimitiveBucket* a, const PrimitiveBucket* b) {
                  return a->slotKey < b->slotKey;
              });

    ExtractedMesh mesh{};
    mesh.sourceMeshIndex = outputSourceMeshIndex;
    const std::string meshFallback = stem + "_Mesh" + std::to_string(gltfMeshIndex);
    const std::string rawMeshName =
        (gltfMesh.name && gltfMesh.name[0] != '\0') ? std::string(gltfMesh.name) : std::string{};
    mesh.suggestedName = SanitizeAsciiName(rawMeshName, meshFallback, 48);

    mesh.boundsMin = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                      std::numeric_limits<float>::max()};
    mesh.boundsMax = {std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(),
                      std::numeric_limits<float>::lowest()};

    for (std::size_t s = 0; s < sortedBuckets.size(); ++s) {
        const PrimitiveBucket& bucket = *sortedBuckets[s];
        const auto baseVertex = static_cast<std::uint32_t>(mesh.vertices.size());
        const auto firstIndex = static_cast<std::uint32_t>(mesh.indices.size());

        mesh.slots.push_back({bucket.slotKey, bucket.materialIndex});
        HostAssetFormat::JetMeshSection section{};
        section.firstIndex = firstIndex;
        section.indexCount = static_cast<std::uint32_t>(bucket.indices.size());
        section.slotIndex = static_cast<std::uint32_t>(s);
        section.reserved = 0;
        mesh.sections.push_back(section);

        for (const auto& v : bucket.vertices) {
            for (int c = 0; c < 3; ++c) {
                mesh.boundsMin[c] = std::min(mesh.boundsMin[c], v.position[c]);
                mesh.boundsMax[c] = std::max(mesh.boundsMax[c], v.position[c]);
            }
            mesh.vertices.push_back(v);
        }
        for (const std::uint32_t idx : bucket.indices) {
            mesh.indices.push_back(baseVertex + idx);
        }
    }

    if (mesh.vertices.size() > HostAssetFormat::kMaxJetMeshVertices ||
        mesh.indices.size() > HostAssetFormat::kMaxJetMeshIndices) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                    "glTF mesh exceeds vertex or index count limit.");
    }
    mesh.indexStride = (mesh.vertices.size() <= 65535u) ? 2u : 4u;
    outMesh = std::move(mesh);
    return Core::RuntimeResult::Success();
}

} // namespace

void GltfExtractionState::WarnOnce(const std::string& msg) {
    if (emittedWarnings.insert(msg).second) {
        warnings->push_back(msg);
    }
}

Core::RuntimeResult GltfExtractionState::RegisterTexture(
    const cgltf_texture_view& view, HostAssetFormat::JetTexColorSpace colorSpace, int& outTexIdx) {
    outTexIdx = -1;
    if (!view.texture || !view.texture->image) {
        return Core::RuntimeResult::Success();
    }
    // Engine shaders currently sample TEXCOORD_0 (uv0) only; binding a texture authored for
    // TEXCOORD_1+ onto uv0 produces corrupted shading (e.g. AO atlas mapped onto tiled fabric).
    const cgltf_int effectiveTexCoord =
        (view.has_transform && view.transform.has_texcoord) ? view.transform.texcoord
                                                            : view.texcoord;
    if (effectiveTexCoord != 0) {
        WarnOnce("Skipping texture slot referencing unsupported TEXCOORD_1+ set.");
        return Core::RuntimeResult::Success();
    }
    const cgltf_size imgIdx = static_cast<cgltf_size>(view.texture->image - data->images);
    const auto key = std::make_pair(imgIdx, colorSpace);
    auto it = textureMap.find(key);
    if (it != textureMap.end()) {
        outTexIdx = it->second;
        return Core::RuntimeResult::Success();
    }

    ExtractedTexture tex{};
    if (const auto r = ReadGltfImageBytes(*view.texture->image, sourceDir, tex.imageBytes); !r) {
        return r;
    }
    std::uint32_t w = 0, h = 0;
    HostAssetFormat::JetTexSourceEncoding enc = HostAssetFormat::JetTexSourceEncoding::Png;
    if (const auto r = ProbeAndValidateImageBytes(tex.imageBytes, w, h, enc); !r) {
        return r;
    }

    const std::size_t texOrdinal = scene->textures.size();
    const std::string fallback = stem + "_" + std::to_string(texOrdinal);
    std::string rawName;
    if (view.texture->name && view.texture->name[0] != '\0') {
        rawName = view.texture->name;
    } else if (view.texture->image->name && view.texture->image->name[0] != '\0') {
        rawName = view.texture->image->name;
    } else if (view.texture->image->uri && !IsDataUri(view.texture->image->uri)) {
        rawName = fs::path(view.texture->image->uri).stem().string();
    }
    tex.suggestedName = SanitizeAsciiName(rawName, fallback, 48);
    tex.colorSpace = colorSpace;
    tex.filterMode = MapFilterMode(view.texture->sampler);
    tex.wrapS = view.texture->sampler ? MapWrapMode(view.texture->sampler->wrap_s)
                                      : HostAssetFormat::JetTexWrapMode::Repeat;
    tex.wrapT = view.texture->sampler ? MapWrapMode(view.texture->sampler->wrap_t)
                                      : HostAssetFormat::JetTexWrapMode::Repeat;

    outTexIdx = static_cast<int>(scene->textures.size());
    scene->textures.push_back(std::move(tex));
    textureMap.emplace(key, outTexIdx);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GltfExtractionState::RegisterMaterial(const cgltf_material* gltfMat,
                                                          int& outMatIdx) {
    const int gltfIdx = gltfMat ? static_cast<int>(gltfMat - data->materials) : -1;
    auto it = materialMap.find(gltfIdx);
    if (it != materialMap.end()) {
        outMatIdx = it->second;
        return Core::RuntimeResult::Success();
    }

    ExtractedMaterial mat{};
    if (!gltfMat) {
        mat.isDefaultFallback = true;
        mat.suggestedName = stem + "_Default";
        mat.slotKey = "default";
        mat.masterMaterial = HostAssetFormat::JetMasterMaterial::StandardPbr;
    } else {
        const std::string fallback = stem + "_" + std::to_string(gltfIdx);
        const std::string rawName =
            (gltfMat->name && gltfMat->name[0] != '\0') ? std::string(gltfMat->name) : std::string{};
        mat.suggestedName = SanitizeAsciiName(rawName, fallback, 48);
        mat.slotKey = SanitizeAsciiName(rawName, "slot_" + std::to_string(gltfIdx),
                                        HostAssetFormat::kMaxJetMeshSlotKeyBytes);

        mat.masterMaterial = gltfMat->unlit ? HostAssetFormat::JetMasterMaterial::Unlit
                                            : HostAssetFormat::JetMasterMaterial::StandardPbr;

        switch (gltfMat->alpha_mode) {
        case cgltf_alpha_mode_mask:
            mat.alphaMode = HostAssetFormat::JetAlphaMode::Mask;
            break;
        case cgltf_alpha_mode_blend:
            mat.alphaMode = HostAssetFormat::JetAlphaMode::Blend;
            break;
        case cgltf_alpha_mode_opaque:
        default:
            mat.alphaMode = HostAssetFormat::JetAlphaMode::Opaque;
            break;
        }
        mat.alphaCutoff = std::clamp(gltfMat->alpha_cutoff, 0.0f, 1.0f);
        mat.doubleSided = gltfMat->double_sided != 0;

        if (gltfMat->has_pbr_metallic_roughness) {
            const auto& pbr = gltfMat->pbr_metallic_roughness;
            for (int i = 0; i < 4; ++i) {
                mat.parameters.baseColorFactor[i] =
                    std::isfinite(pbr.base_color_factor[i])
                        ? std::clamp(pbr.base_color_factor[i], 0.0f, 1.0f)
                        : 1.0f;
            }
            mat.parameters.metallicFactor = std::clamp(pbr.metallic_factor, 0.0f, 1.0f);
            mat.parameters.roughnessFactor = std::clamp(pbr.roughness_factor, 0.0f, 1.0f);
            if (const auto r = RegisterTexture(pbr.base_color_texture,
                                               HostAssetFormat::JetTexColorSpace::Srgb,
                                               mat.baseColorTexIndex);
                !r) {
                return r;
            }
            if (const auto r = RegisterTexture(pbr.metallic_roughness_texture,
                                               HostAssetFormat::JetTexColorSpace::Linear,
                                               mat.metallicRoughnessTexIndex);
                !r) {
                return r;
            }
        }
        if (gltfMat->normal_texture.texture) {
            mat.parameters.normalScale = std::isfinite(gltfMat->normal_texture.scale)
                                             ? std::max(0.0f, gltfMat->normal_texture.scale)
                                             : 1.0f;
            if (const auto r = RegisterTexture(gltfMat->normal_texture,
                                               HostAssetFormat::JetTexColorSpace::Linear,
                                               mat.normalTexIndex);
                !r) {
                return r;
            }
        }
        if (gltfMat->occlusion_texture.texture) {
            mat.parameters.occlusionStrength =
                std::clamp(gltfMat->occlusion_texture.scale, 0.0f, 1.0f);
            if (const auto r = RegisterTexture(gltfMat->occlusion_texture,
                                               HostAssetFormat::JetTexColorSpace::Linear,
                                               mat.occlusionTexIndex);
                !r) {
                return r;
            }
        }
        for (int i = 0; i < 3; ++i) {
            mat.parameters.emissiveFactor[i] =
                std::isfinite(gltfMat->emissive_factor[i])
                    ? std::clamp(gltfMat->emissive_factor[i], 0.0f, 1.0f)
                    : 0.0f;
        }
        if (gltfMat->emissive_texture.texture) {
            if (const auto r = RegisterTexture(gltfMat->emissive_texture,
                                               HostAssetFormat::JetTexColorSpace::Srgb,
                                               mat.emissiveTexIndex);
                !r) {
                return r;
            }
        }
    }

    outMatIdx = static_cast<int>(scene->materials.size());
    scene->materials.push_back(std::move(mat));
    materialMap.emplace(gltfIdx, outMatIdx);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GltfExtractionState::ExtractMesh(const cgltf_mesh& gltfMesh,
                                                     std::uint32_t gltfMeshIndex,
                                                     const float* bakeMatrix,
                                                     std::uint32_t outputSourceMeshIndex,
                                                     ExtractedMesh& outMesh) {
    BakeTransform bake{};
    bake.matrix = bakeMatrix;
    if (bakeMatrix) {
        const Vec3 c0{bakeMatrix[0], bakeMatrix[1], bakeMatrix[2]};
        const Vec3 c1{bakeMatrix[4], bakeMatrix[5], bakeMatrix[6]};
        const Vec3 c2{bakeMatrix[8], bakeMatrix[9], bakeMatrix[10]};
        bake.det = Dot(c0, Cross(c1, c2));
        if (!std::isfinite(bake.det) || std::fabs(bake.det) < 1e-12f) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Singular parent transform matrix cannot be baked into mesh.");
        }
        const float invDet = 1.0f / bake.det;
        bake.invTransCol0 = Scale(Cross(c1, c2), invDet);
        bake.invTransCol1 = Scale(Cross(c2, c0), invDet);
        bake.invTransCol2 = Scale(Cross(c0, c1), invDet);
    }

    std::map<int, PrimitiveBucket> bucketsByMat;
    bool hasAnyTrianglePrimitive = false;
    for (cgltf_size p = 0; p < gltfMesh.primitives_count; ++p) {
        const cgltf_primitive& prim = gltfMesh.primitives[p];
        if (prim.targets_count > 0)
            WarnOnce("Ignoring glTF morph targets.");
        if (prim.type == cgltf_primitive_type_points || prim.type == cgltf_primitive_type_lines ||
            prim.type == cgltf_primitive_type_line_loop ||
            prim.type == cgltf_primitive_type_line_strip) {
            WarnOnce("Ignoring non-triangle primitive (POINTS/LINES).");
            continue;
        }
        if (prim.type != cgltf_primitive_type_triangles &&
            prim.type != cgltf_primitive_type_triangle_strip &&
            prim.type != cgltf_primitive_type_triangle_fan) {
            WarnOnce("Ignoring unsupported primitive topology.");
            continue;
        }

        PrimitiveAccessors acc{};
        std::vector<std::uint32_t> triIndices;
        if (const auto r = ExtractPrimitiveTriangles(prim, *this, acc, triIndices); !r)
            return r;
        if (triIndices.size() < 3)
            continue;
        hasAnyTrianglePrimitive = true;

        std::vector<HostAssetFormat::JetMeshVertex> verts;
        if (const auto r = BuildPrimitiveVertices(acc, bake, verts, triIndices); !r)
            return r;

        int matIdx = -1;
        if (const auto r = RegisterMaterial(prim.material, matIdx); !r)
            return r;
        auto& bucket = bucketsByMat[matIdx];
        if (bucket.materialIndex == -1) {
            bucket.materialIndex = matIdx;
            bucket.slotKey = scene->materials[static_cast<std::size_t>(matIdx)].slotKey;
        }
        if (verts.size() > HostAssetFormat::kMaxJetMeshVertices - bucket.vertices.size() ||
            triIndices.size() > HostAssetFormat::kMaxJetMeshIndices - bucket.indices.size()) {
            return Fail(Core::RuntimeResultCode::CapacityExceeded,
                        "glTF mesh exceeds vertex or index count limit.");
        }
        const auto baseVertex = static_cast<std::uint32_t>(bucket.vertices.size());
        bucket.vertices.insert(bucket.vertices.end(), verts.begin(), verts.end());
        bucket.indices.reserve(bucket.indices.size() + triIndices.size());
        for (const std::uint32_t idx : triIndices) {
            bucket.indices.push_back(baseVertex + idx);
        }
    }

    if (!hasAnyTrianglePrimitive || bucketsByMat.empty()) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "glTF mesh contains no valid triangle primitives.");
    }
    return AssembleExtractedMesh(stem, gltfMesh, gltfMeshIndex, outputSourceMeshIndex, bucketsByMat,
                                 outMesh);
}

} // namespace JetEngine::AssetCooker::Detail
