#include "IAssetCookerHandler.h"

#include "CookedEnvelopeWriter.h"
#include "ImportCommon.h"
#include "JetTexCodec.h"
#include "MipmapGen.h"

#include <filesystem>

namespace JetEngine::AssetCooker {

namespace {

namespace A = JetEngine::Asset;
namespace HAF = JetEngine::HostAssetFormat;
namespace fs = std::filesystem;

class TextureCookerHandler final : public IAssetCookerHandler {
public:
    [[nodiscard]] const char* SourceExtension() const noexcept override { return ".jettex"; }
    [[nodiscard]] Asset::AssetTypeId TypeId() const noexcept override {
        return Asset::kAssetTypeTexture;
    }
    [[nodiscard]] std::uint32_t CookOrder() const noexcept override { return 100; }
    [[nodiscard]] Core::RuntimeResult CookFile(const std::string& relPath, CookContext& ctx) const override;
};

Core::RuntimeResult TextureCookerHandler::CookFile(const std::string& relPath, CookContext& ctx) const {
    Bytes rawBytes;
    if (const auto r = ReadFileBytes(ctx.projectRoot / fs::u8path(relPath), rawBytes); !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }
    HAF::JetTexData tex{};
    if (const auto r = HAF::DecodeJetTex({rawBytes.data(), rawBytes.size()}, tex); !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }
    if (!ctx.seenAssetIds.insert(tex.assetId.bytes).second) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Duplicate AssetId in " + relPath);
    }

    Bytes baseRgba8;
    if (const auto r = DecodeJetTexToRgba8(tex, baseRgba8); !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }

    std::vector<MipLevel> mips;
    if (const auto r = GenerateMipmapChain(baseRgba8, tex.width, tex.height, tex.colorSpace,
                                           tex.generateMipmaps, mips);
        !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }

    const std::uint32_t colorSpaceVal =
        (tex.colorSpace == HAF::JetTexColorSpace::Srgb) ? 1u : 0u;
    Bytes texInfo;
    for (const std::uint32_t v :
         {tex.width, tex.height, static_cast<std::uint32_t>(mips.size()),
          1u, // RGBA8
          colorSpaceVal, 0u, 0u, 0u}) {
        AppendU32(texInfo, v);
    }

    std::vector<CookedChunkInput> chunks;
    chunks.reserve(1 + mips.size());
    chunks.push_back(CookedChunkInput{4u, 1u, 32u, 0u, std::move(texInfo)});
    for (std::uint32_t level = 0; level < static_cast<std::uint32_t>(mips.size()); ++level) {
        auto& mip = mips[level];
        chunks.push_back(CookedChunkInput{3u, mip.height, mip.width * 4u, level,
                                          std::move(mip.rgba8)});
    }

    CookedAssetRecord rec{};
    if (const auto r =
            EncodeEnvelope("JetEngineAssetCooker/1/", "JETCOOK1", 1u, tex.assetId,
                           static_cast<std::uint32_t>(A::AssetKind::Texture), chunks, {}, rec);
        !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }
    rec.relPath = "Textures/" + A::ToString(rec.id) + ".jec";

    ctx.cookedTexByPath.emplace(relPath, ctx.cookedAssets.size());
    ctx.cookedAssets.push_back(std::move(rec));
    return Core::RuntimeResult::Success();
}

} // namespace

const IAssetCookerHandler& GetTextureCookerHandler() noexcept {
    static const TextureCookerHandler handler;
    return handler;
}

} // namespace JetEngine::AssetCooker
