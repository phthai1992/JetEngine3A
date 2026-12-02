#include "IAssetCookerHandler.h"

#include "CookedEnvelopeWriter.h"
#include "ImportCommon.h"
#include "MaterialTomlParser.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <vector>

namespace JetEngine::AssetCooker {

namespace {

namespace A = JetEngine::Asset;
namespace HAF = JetEngine::HostAssetFormat;
namespace fs = std::filesystem;

class MaterialCookerHandler final : public IAssetCookerHandler {
public:
    [[nodiscard]] const char* SourceExtension() const noexcept override { return ".jetmat"; }
    [[nodiscard]] Asset::AssetTypeId TypeId() const noexcept override {
        return Asset::kAssetTypeMaterial;
    }
    [[nodiscard]] std::uint32_t CookOrder() const noexcept override { return 200; }
    [[nodiscard]] Core::RuntimeResult CookFile(const std::string& relPath, CookContext& ctx) const override;
};

Core::RuntimeResult MaterialCookerHandler::CookFile(const std::string& relPath, CookContext& ctx) const {
    std::string tomlText;
    if (const auto r = ReadFileText(ctx.projectRoot / fs::u8path(relPath), tomlText); !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }
    HAF::JetMaterialDesc mat{};
    if (const auto r = ParseJetMaterialToml(tomlText, mat); !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }
    if (!ctx.seenAssetIds.insert(mat.assetId.bytes).second) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Duplicate AssetId in " + relPath);
    }

    // Validate and collect all 5 PBR texture slots
    const std::array<std::pair<const char*, const std::string*>, 5> slotPaths{{
        {"baseColorMap", &mat.textures.baseColorMap},
        {"metallicRoughnessMap", &mat.textures.metallicRoughnessMap},
        {"normalMap", &mat.textures.normalMap},
        {"occlusionMap", &mat.textures.occlusionMap},
        {"emissiveMap", &mat.textures.emissiveMap},
    }};

    std::uint32_t textureMask = 0u;
    std::array<A::AssetId, A::kCookedMaterialTextureSlots> slotTextureIds{};
    std::vector<std::pair<A::AssetId, A::ContentKey>> uniqueTexDeps;
    uniqueTexDeps.reserve(5u);

    for (std::size_t slot = 0; slot < slotPaths.size(); ++slot) {
        const auto& [fieldName, texPath] = slotPaths[slot];
        if (texPath->empty()) {
            continue;
        }
        const auto itTex = ctx.cookedTexByPath.find(*texPath);
        if (itTex == ctx.cookedTexByPath.end()) {
            return Fail(Core::RuntimeResultCode::NotFound,
                        relPath + ": " + fieldName +
                            " texture not found in Content/: " + *texPath);
        }
        const auto& texRec = ctx.cookedAssets[itTex->second];
        if (mat.masterMaterial == HAF::JetMasterMaterial::Unlit && slot != 0u) {
            continue;
        }
        textureMask |= (1u << static_cast<std::uint32_t>(slot));
        slotTextureIds[slot] = texRec.id;
        uniqueTexDeps.emplace_back(texRec.id, texRec.key);
    }

    std::uint32_t variantId = 1u;
    if (mat.masterMaterial == HAF::JetMasterMaterial::Unlit) {
        variantId = ((textureMask & 1u) != 0u) ? 2u : 1u;
    } else {
        switch (mat.alphaMode) {
        case HAF::JetAlphaMode::Opaque:
            variantId = 3u;
            break;
        case HAF::JetAlphaMode::Mask:
            variantId = 4u;
            break;
        case HAF::JetAlphaMode::Blend:
            variantId = 5u;
            break;
        }
    }

    A::ContentKey materialKey{};
    if (const auto r = ctx.EnsureVariantKey(variantId, materialKey); !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }

    std::sort(uniqueTexDeps.begin(), uniqueTexDeps.end(),
              [](const auto& a, const auto& b) { return a.first.bytes < b.first.bytes; });
    uniqueTexDeps.erase(
        std::unique(uniqueTexDeps.begin(), uniqueTexDeps.end(),
                    [](const auto& a, const auto& b) { return a.first == b.first; }),
        uniqueTexDeps.end());

    Bytes matBytes;
    matBytes.reserve(A::kCookedMaterialV2ByteSize);
    AppendRaw(matBytes, std::array<char, 4>{'J', 'M', 'A', 'T'});
    AppendU16(matBytes, static_cast<std::uint16_t>(A::kCookedMaterialV2Version));
    matBytes.push_back(static_cast<std::uint8_t>(variantId));
    matBytes.push_back(static_cast<std::uint8_t>(mat.doubleSided ? 1u : 0u));
    AppendU32(matBytes, textureMask);
    AppendU32(matBytes, 0u);
    AppendRaw(matBytes, materialKey.bytes);
    for (float c : mat.parameters.baseColorFactor) {
        AppendFloat(matBytes, c);
    }
    for (float c : mat.parameters.emissiveFactor) {
        AppendFloat(matBytes, c);
    }
    AppendFloat(matBytes, mat.parameters.metallicFactor);
    AppendFloat(matBytes, mat.parameters.roughnessFactor);
    AppendFloat(matBytes, mat.parameters.normalScale);
    AppendFloat(matBytes, mat.parameters.occlusionStrength);
    AppendFloat(matBytes, mat.alphaCutoff);
    for (const auto& texId : slotTextureIds) {
        AppendRaw(matBytes, texId.bytes);
    }

    Bytes depChunkBytes;
    Bytes depBytes;
    depChunkBytes.reserve(uniqueTexDeps.size() * 48u);
    depBytes.reserve(32u + uniqueTexDeps.size() * 32u);
    AppendRaw(depBytes, materialKey.bytes);

    std::vector<A::AssetId> deps;
    deps.reserve(uniqueTexDeps.size());
    for (const auto& [texId, texKey] : uniqueTexDeps) {
        AppendRaw(depChunkBytes, texId.bytes);
        AppendRaw(depChunkBytes, texKey.bytes);
        AppendRaw(depBytes, texKey.bytes);
        deps.push_back(texId);
    }

    CookedAssetRecord rec{};
    if (const auto r = EncodeEnvelope(
            "JetEngineAssetCooker/1/", "JETCOOK1", 1u, mat.assetId,
            static_cast<std::uint32_t>(A::AssetKind::Material),
            {
                CookedChunkInput{5u, 1u, 0u, 0u, std::move(matBytes)},
                CookedChunkInput{A::kChunkTagDeps, static_cast<std::uint32_t>(uniqueTexDeps.size()),
                                  48u, 0u, std::move(depChunkBytes)},
            },
            depBytes, rec);
        !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }
    rec.relPath = "Materials/" + A::ToString(rec.id) + ".jec";
    rec.dependencies = std::move(deps);

    ctx.cookedMatByPath.emplace(relPath, ctx.cookedAssets.size());
    ctx.cookedAssets.push_back(std::move(rec));
    return Core::RuntimeResult::Success();
}

} // namespace

const IAssetCookerHandler& GetMaterialCookerHandler() noexcept {
    static const MaterialCookerHandler handler;
    return handler;
}

} // namespace JetEngine::AssetCooker
