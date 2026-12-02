#include "IAssetCookerHandler.h"

#include "CookedEnvelopeWriter.h"
#include "EnvCooker.h"
#include "ImportCommon.h"
#include "JetEnvCodec.h"

#include <filesystem>

namespace JetEngine::AssetCooker {

namespace {

namespace A = JetEngine::Asset;
namespace HAF = JetEngine::HostAssetFormat;
namespace fs = std::filesystem;

class EnvCookerHandler final : public IAssetCookerHandler {
public:
    [[nodiscard]] const char* SourceExtension() const noexcept override { return ".jetenv"; }
    [[nodiscard]] Asset::AssetTypeId TypeId() const noexcept override {
        return Asset::kAssetTypeEnvironment;
    }
    [[nodiscard]] std::uint32_t CookOrder() const noexcept override { return 400; }
    [[nodiscard]] Core::RuntimeResult CookFile(const std::string& relPath, CookContext& ctx) const override;
};

Core::RuntimeResult EnvCookerHandler::CookFile(const std::string& relPath, CookContext& ctx) const {
    Bytes rawBytes;
    if (const auto r = ReadFileBytes(ctx.projectRoot / fs::u8path(relPath), rawBytes); !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }
    HAF::JetEnvData env{};
    if (const auto r = HAF::DecodeJetEnv({rawBytes.data(), rawBytes.size()}, env); !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }
    if (!ctx.seenAssetIds.insert(env.assetId.bytes).second) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Duplicate AssetId in " + relPath);
    }

    EnvCookOptions envOpts{};
    envOpts.platform = ctx.options->platform;
    envOpts.profile = ctx.options->profile;
    envOpts.cmgenPath = ctx.options->cmgenPath;
    CookedEnvironmentOutput cooked{};
    if (const auto r = CookEnvironmentData(env, envOpts, cooked); !r) {
        return Fail(r.Code(), relPath + ": " + r.Message());
    }

    CookedAssetRecord rec{};
    rec.id = cooked.id;
    rec.key = cooked.key;
    rec.digest = cooked.digest;
    rec.kind = static_cast<std::uint32_t>(A::AssetKind::Environment);
    rec.typeId = Asset::kAssetTypeEnvironment;
    rec.relPath = "Environments/" + A::ToString(rec.id) + ".jec";
    rec.byteSize = cooked.byteSize;
    rec.bytes = std::move(cooked.bytes);
    ctx.cookedAssets.push_back(std::move(rec));
    return Core::RuntimeResult::Success();
}

} // namespace

const IAssetCookerHandler& GetEnvCookerHandler() noexcept {
    static const EnvCookerHandler handler;
    return handler;
}

} // namespace JetEngine::AssetCooker
