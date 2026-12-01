#include "ImageImporter.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"

#include <climits>
#include <cstring>

namespace JetEngine::AssetCooker {

namespace fs = std::filesystem;

namespace {

bool DetectImageEncoding(const std::vector<std::uint8_t>& bytes,
                         HostAssetFormat::JetTexSourceEncoding& outEncoding) {
    if (bytes.size() >= 8 && bytes[0] == 0x89u && bytes[1] == 0x50u && bytes[2] == 0x4Eu &&
        bytes[3] == 0x47u && bytes[4] == 0x0Du && bytes[5] == 0x0Au && bytes[6] == 0x1Au &&
        bytes[7] == 0x0Au) {
        outEncoding = HostAssetFormat::JetTexSourceEncoding::Png;
        return true;
    }
    if (bytes.size() >= 3 && bytes[0] == 0xFFu && bytes[1] == 0xD8u && bytes[2] == 0xFFu) {
        outEncoding = HostAssetFormat::JetTexSourceEncoding::Jpeg;
        return true;
    }
    return false;
}

} // namespace

bool IsSupportedImageExtension(const fs::path& path) {
    const std::string ext = ToLowerAscii(path.extension().string());
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg";
}

Core::RuntimeResult ProbeAndValidateImageBytes(const std::vector<std::uint8_t>& bytes,
                                               std::uint32_t& outWidth, std::uint32_t& outHeight,
                                               HostAssetFormat::JetTexSourceEncoding& outEncoding) {
    if (bytes.empty() || bytes.size() > static_cast<std::size_t>(INT_MAX)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Image payload is empty or too large.");
    }
    HostAssetFormat::JetTexSourceEncoding encoding = HostAssetFormat::JetTexSourceEncoding::Png;
    if (!DetectImageEncoding(bytes, encoding)) {
        return Fail(Core::RuntimeResultCode::Unsupported,
                    "Image must be a valid PNG or JPEG stream.");
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    if (!stbi_info_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height,
                               &channels)) {
        const char* reason = stbi_failure_reason();
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    std::string("Failed to parse image header: ") +
                        (reason ? reason : "unknown error"));
    }
    if (width < static_cast<int>(HostAssetFormat::kMinJetTexDimension) ||
        height < static_cast<int>(HostAssetFormat::kMinJetTexDimension)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Image dimensions must be >= 1x1.");
    }
    if (static_cast<std::uint32_t>(width) > HostAssetFormat::kMaxJetTexDimension ||
        static_cast<std::uint32_t>(height) > HostAssetFormat::kMaxJetTexDimension) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                    "Image dimensions exceed maximum supported 16384x16384 limit.");
    }

    // Verify full decode succeeds to reject truncated or corrupt streams.
    int decW = 0;
    int decH = 0;
    int decC = 0;
    stbi_uc* pixels =
        stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &decW, &decH, &decC, 4);
    if (!pixels) {
        const char* reason = stbi_failure_reason();
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    std::string("Failed to decode image payload: ") +
                        (reason ? reason : "unknown error"));
    }
    stbi_image_free(pixels);

    outWidth = static_cast<std::uint32_t>(width);
    outHeight = static_cast<std::uint32_t>(height);
    outEncoding = encoding;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult BuildJetTexFromImageBytes(const std::vector<std::uint8_t>& imageBytes,
                                              const BuildJetTexParams& params,
                                              HostAssetFormat::JetTexData& outTex,
                                              std::vector<std::uint8_t>& outEncodedBytes) {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    HostAssetFormat::JetTexSourceEncoding encoding = HostAssetFormat::JetTexSourceEncoding::Png;
    const Core::RuntimeResult probe =
        ProbeAndValidateImageBytes(imageBytes, width, height, encoding);
    if (!probe) {
        return probe;
    }

    HostAssetFormat::JetTexData tex{};
    tex.assetId = params.assetId.IsValid() ? params.assetId : GenerateAssetId();
    tex.width = width;
    tex.height = height;
    tex.colorSpace = params.colorSpace;
    tex.generateMipmaps = params.generateMipmaps;
    tex.filterMode = params.filterMode;
    tex.wrapS = params.wrapS;
    tex.wrapT = params.wrapT;
    tex.sourceEncoding = encoding;
    tex.importSource = params.importSource;
    tex.payload = imageBytes;

    std::vector<std::uint8_t> encoded;
    const Core::RuntimeResult enc = HostAssetFormat::EncodeJetTex(tex, encoded);
    if (!enc) {
        return enc;
    }

    outTex = std::move(tex);
    outEncodedBytes = std::move(encoded);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ImportStandaloneImage(const ImportOptions& options, ImportReport& outReport) {
    if (!IsSupportedImageExtension(options.sourcePath)) {
        return Fail(Core::RuntimeResultCode::Unsupported,
                    "Unsupported image extension (expected .png, .jpg, or .jpeg).");
    }

    std::string destContentDir;
    if (const auto r = NormalizeContentDir(options.destContentDir, destContentDir); !r) {
        return r;
    }

    std::vector<std::uint8_t> rawBytes;
    if (const auto r = ReadFileBytes(options.sourcePath, rawBytes); !r) {
        return r;
    }

    std::string importSource;
    if (const auto r =
            MakeImportSourceString(options.sourcePath, options.projectRoot, importSource);
        !r) {
        return r;
    }

    const std::string stem = SanitizeAsciiName(options.sourcePath.stem().string(), "Texture", 64);
    const std::string texDir =
        options.createSubfolders ? JoinContentPath(destContentDir, "Textures") : destContentDir;
    const std::string outContentPath = JoinContentPath(texDir, stem + ".jettex");
    if (!HostAssetFormat::IsValidContentTexturePath(outContentPath)) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Resulting .jettex path is invalid: " + outContentPath);
    }

    const fs::path fullOutPath = options.projectRoot.empty()
                                     ? fs::path(outContentPath)
                                     : (options.projectRoot / outContentPath);
    if (const auto r = CheckOutputCollision(fullOutPath, outContentPath, options.overwrite); !r) {
        return r;
    }

    BuildJetTexParams params{};
    params.colorSpace = HostAssetFormat::JetTexColorSpace::Srgb;
    params.generateMipmaps = true;
    params.filterMode = HostAssetFormat::JetTexFilterMode::LinearMipmapLinear;
    params.wrapS = HostAssetFormat::JetTexWrapMode::Repeat;
    params.wrapT = HostAssetFormat::JetTexWrapMode::Repeat;
    params.importSource = importSource;

    HostAssetFormat::JetTexData tex{};
    std::vector<std::uint8_t> encoded;
    if (const auto r = BuildJetTexFromImageBytes(rawBytes, params, tex, encoded); !r) {
        return r;
    }

    if (const auto r = WriteFileBytes(fullOutPath, encoded); !r) {
        return r;
    }

    outReport.primaryAssetPath = outContentPath;
    outReport.emittedAssets.push_back(outContentPath);
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::AssetCooker
