#include "IAssetCookerHandler.h"

#include "CookedEnvelopeWriter.h"
#include "CookedPayload.h"
#include "ImportCommon.h"
#include "JetMeshCodec.h"
#include "MeshSections.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <vector>

namespace JetEngine::AssetCooker {

namespace {

namespace A = JetEngine::Asset;
namespace HAF = JetEngine::HostAssetFormat;
namespace fs = std::filesystem;

class MeshCookerHandler final : public IAssetCookerHandler {
public:
    [[nodiscard]] const char* SourceExtension() const noexcept override { return ".jetmesh"; }
    [[nodiscard]] Asset::AssetTypeId TypeId() const noexcept override {
        return Asset::kAssetTypeMesh;
    }
    [[nodiscard]] std::uint32_t CookOrder() const noexcept override { return 300; }
    [[nodiscard]] Core::RuntimeResult CookFile(const std::string& relPath, CookContext& ctx) const override;
};

Core::RuntimeResult MeshCookerHandler::CookFile(const std::string& relPath, CookContext& ctx) const {
    Bytes rawBytes;
    if (const auto r = ReadFileBytes(ctx.projectRoot / fs::u8path(relPath), rawBytes); !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }
    HAF::JetMeshData mesh{};
    if (const auto r = HAF::DecodeJetMesh({rawBytes.data(), rawBytes.size()}, mesh); !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }
    if (!ctx.seenAssetIds.insert(mesh.assetId.bytes).second) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Duplicate AssetId in " + relPath);
    }

    // Pack indices
    const std::uint32_t maxIndex = *std::max_element(mesh.indices.begin(), mesh.indices.end());
    const std::uint32_t indexStride = (maxIndex <= 65535u) ? 2u : 4u;
    Bytes indexBytes;
    indexBytes.reserve(mesh.indices.size() * indexStride);
    for (const std::uint32_t idx : mesh.indices) {
        if (indexStride == 2u) {
            indexBytes.push_back(static_cast<std::uint8_t>(idx & 0xFFu));
            indexBytes.push_back(static_cast<std::uint8_t>((idx >> 8) & 0xFFu));
        } else {
            AppendU32(indexBytes, idx);
        }
    }

    const bool cookLegacyV1 = ((mesh.flags & HAF::kJetMeshFlagLegacyCook1) != 0u) &&
                              mesh.slots.size() == 1u && mesh.sections.size() == 1u;
    if (cookLegacyV1) {
        // Legacy 32B (pos3 + normal3 + uv2) for JETCOOK1 fallback
        Bytes vertices32;
        vertices32.reserve(mesh.vertices.size() * 32u);
        for (const auto& v : mesh.vertices) {
            AppendFloat(vertices32, v.position[0]);
            AppendFloat(vertices32, v.position[1]);
            AppendFloat(vertices32, v.position[2]);
            AppendFloat(vertices32, v.normal[0]);
            AppendFloat(vertices32, v.normal[1]);
            AppendFloat(vertices32, v.normal[2]);
            AppendFloat(vertices32, v.uv[0]);
            AppendFloat(vertices32, v.uv[1]);
        }
        CookedAssetRecord rec{};
        if (const auto r =
                EncodeEnvelope("JetEngineAssetCooker/1/", "JETCOOK1", 1u, mesh.assetId,
                               static_cast<std::uint32_t>(A::AssetKind::Mesh),
                               {
                                   CookedChunkInput{1u, static_cast<std::uint32_t>(mesh.vertices.size()),
                                                     32u, 0u, std::move(vertices32)},
                                   CookedChunkInput{2u, static_cast<std::uint32_t>(mesh.indices.size()),
                                                     indexStride, 0u, std::move(indexBytes)},
                               },
                               {}, rec);
            !r) {
            return Fail(r.Code(), relPath + ": " + r.Message());
        }
        rec.relPath = "Meshes/" + A::ToString(rec.id) + ".jec";
        ctx.cookedAssets.push_back(std::move(rec));
        return Core::RuntimeResult::Success();
    }

    // Full 48B vertices (pos3 + normal3 + tangent4 + uv2) for JETCOOK3 PBR meshes
    Bytes vertices48;
    vertices48.reserve(mesh.vertices.size() * 48u);
    for (const auto& v : mesh.vertices) {
        AppendFloat(vertices48, v.position[0]);
        AppendFloat(vertices48, v.position[1]);
        AppendFloat(vertices48, v.position[2]);
        AppendFloat(vertices48, v.normal[0]);
        AppendFloat(vertices48, v.normal[1]);
        AppendFloat(vertices48, v.normal[2]);
        AppendFloat(vertices48, v.tangent[0]);
        AppendFloat(vertices48, v.tangent[1]);
        AppendFloat(vertices48, v.tangent[2]);
        AppendFloat(vertices48, v.tangent[3]);
        AppendFloat(vertices48, v.uv[0]);
        AppendFloat(vertices48, v.uv[1]);
    }

    // Resolve slot defaultMaterialPath -> AssetId + ContentKey
    Bytes slotBytes;
    slotBytes.reserve(mesh.slots.size() * 80u);
    std::vector<std::pair<A::AssetId, A::ContentKey>> defaultMats;
    defaultMats.reserve(mesh.slots.size());
    for (const auto& slot : mesh.slots) {
        const auto itMat = ctx.cookedMatByPath.find(slot.defaultMaterialPath);
        if (itMat == ctx.cookedMatByPath.end()) {
            return Fail(
                Core::RuntimeResultCode::NotFound,
                relPath + ": slot '" + slot.slotKey +
                    "' defaultMaterialPath not found in Content/: " + slot.defaultMaterialPath);
        }
        const auto& matRec = ctx.cookedAssets[itMat->second];
        std::array<char, 64> paddedKey{};
        std::copy(slot.slotKey.begin(), slot.slotKey.end(), paddedKey.begin());
        AppendRaw(slotBytes, paddedKey);
        AppendRaw(slotBytes, matRec.id.bytes);
        defaultMats.emplace_back(matRec.id, matRec.key);
    }

    std::sort(defaultMats.begin(), defaultMats.end(),
              [](const auto& a, const auto& b) { return a.first.bytes < b.first.bytes; });
    defaultMats.erase(
        std::unique(defaultMats.begin(), defaultMats.end(),
                    [](const auto& a, const auto& b) { return a.first == b.first; }),
        defaultMats.end());

    Bytes sectionBytes;
    sectionBytes.reserve(mesh.sections.size() * 16u);
    for (const auto& sec : mesh.sections) {
        AppendU32(sectionBytes, sec.firstIndex);
        AppendU32(sectionBytes, sec.indexCount);
        AppendU32(sectionBytes, sec.slotIndex);
        AppendU32(sectionBytes, 0u);
    }

    Bytes depsBytes;
    Bytes keyDeps;
    depsBytes.reserve(defaultMats.size() * 48u);
    keyDeps.reserve(defaultMats.size() * 32u);
    std::vector<A::AssetId> depIds;
    depIds.reserve(defaultMats.size());
    for (const auto& [matId, matKey] : defaultMats) {
        AppendRaw(depsBytes, matId.bytes);
        AppendRaw(depsBytes, matKey.bytes);
        AppendRaw(keyDeps, matKey.bytes);
        depIds.push_back(matId);
    }

    CookedAssetRecord rec{};
    if (const auto r = EncodeEnvelope(
            "JetMeshSectionsCook/1/", "JETCOOK3", A::kCookedEnvelopeVersion3, mesh.assetId,
            static_cast<std::uint32_t>(A::AssetKind::Mesh),
            {
                CookedChunkInput{1u, static_cast<std::uint32_t>(mesh.vertices.size()), 48u, 0u,
                                 std::move(vertices48)},
                CookedChunkInput{2u, static_cast<std::uint32_t>(mesh.indices.size()), indexStride,
                                 0u, std::move(indexBytes)},
                CookedChunkInput{A::kChunkTagMeshSlots,
                                 static_cast<std::uint32_t>(mesh.slots.size()), 80u, 0u,
                                 std::move(slotBytes)},
                CookedChunkInput{A::kChunkTagMeshSections,
                                 static_cast<std::uint32_t>(mesh.sections.size()), 16u, 0u,
                                 std::move(sectionBytes)},
                CookedChunkInput{A::kChunkTagDeps, static_cast<std::uint32_t>(defaultMats.size()), 48u,
                                 0u, std::move(depsBytes)},
            },
            keyDeps, rec);
        !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }

    // Extra verification with DecodeMeshSections
    const A::CookedPayloadDesc expected{rec.id, rec.key, rec.digest, A::AssetKind::Mesh,
                                        rec.byteSize};
    A::CookedPayloadView view{};
    if (const auto r =
            A::ValidateCookedPayload({rec.bytes.data(), rec.bytes.size()}, expected, {}, view);
        !r) {
        return Fail(r.Code(), relPath + ": cooked mesh failed validation.");
    }
    A::MeshSectionsView secView{};
    if (const auto r = A::DecodeMeshSections(view, secView); !r) {
        return Fail(r.Code(), relPath + ": cooked mesh failed DecodeMeshSections.");
    }

    rec.relPath = "Meshes/" + A::ToString(rec.id) + ".jec";
    rec.dependencies = std::move(depIds);
    ctx.cookedAssets.push_back(std::move(rec));
    return Core::RuntimeResult::Success();
}

} // namespace

const IAssetCookerHandler& GetMeshCookerHandler() noexcept {
    static const MeshCookerHandler handler;
    return handler;
}

} // namespace JetEngine::AssetCooker
