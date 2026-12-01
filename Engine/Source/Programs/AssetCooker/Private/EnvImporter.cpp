#include "EnvImporter.h"

#include "JetEnvCodec.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace JetEngine::AssetCooker {
namespace {

namespace fs = std::filesystem;
namespace HAF = JetEngine::HostAssetFormat;

constexpr double kPi = 3.14159265358979323846;

bool HasHdrHeader(const std::vector<std::uint8_t>& bytes) noexcept {
    if (bytes.size() < 11) {
        return false;
    }
    return std::memcmp(bytes.data(), "#?RADIANCE", 10) == 0 ||
           std::memcmp(bytes.data(), "#?RGBE", 6) == 0;
}

bool HasExrHeader(const std::vector<std::uint8_t>& bytes) noexcept {
    if (bytes.size() < 8) {
        return false;
    }
    return bytes[0] == 0x76u && bytes[1] == 0x2Fu && bytes[2] == 0x31u && bytes[3] == 0x01u;
}

Core::RuntimeResult DetectSourceEncoding(const fs::path& sourcePath,
                                         const std::vector<std::uint8_t>& bytes,
                                         HAF::JetEnvSourceEncoding& outEncoding) {
    const std::string ext = ToLowerAscii(sourcePath.extension().string());
    if (ext == ".hdr") {
        if (!HasHdrHeader(bytes)) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Source .hdr file does not start with #?RADIANCE or #?RGBE header.");
        }
        outEncoding = HAF::JetEnvSourceEncoding::Hdr;
        return Core::RuntimeResult::Success();
    }
    if (ext == ".exr") {
        if (!HasExrHeader(bytes)) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Source .exr file does not start with valid OpenEXR magic.");
        }
        outEncoding = HAF::JetEnvSourceEncoding::Exr;
        return Core::RuntimeResult::Success();
    }
    return Fail(Core::RuntimeResultCode::Unsupported,
                "Unsupported environment source extension: " + ext);
}

void EncodeRgbePixel(float r, float g, float b, std::uint8_t out[4]) noexcept {
    const float maxVal = std::max(r, std::max(g, b));
    if (maxVal < 1e-32F) {
        out[0] = out[1] = out[2] = out[3] = 0;
        return;
    }
    int exponent = 0;
    const float mantissa = std::frexp(maxVal, &exponent) * 256.0F / maxVal;
    out[0] = static_cast<std::uint8_t>(std::clamp(r * mantissa, 0.0F, 255.0F));
    out[1] = static_cast<std::uint8_t>(std::clamp(g * mantissa, 0.0F, 255.0F));
    out[2] = static_cast<std::uint8_t>(std::clamp(b * mantissa, 0.0F, 255.0F));
    out[3] = static_cast<std::uint8_t>(std::clamp(exponent + 128, 0, 255));
}

// Deterministic 256x128 analytic daylight equirectangular Radiance .hdr image.
std::vector<std::uint8_t> BuildDeterministicDaylightHdr() {
    constexpr int kWidth = 256;
    constexpr int kHeight = 128;

    const std::string header =
        "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y " + std::to_string(kHeight) + " +X " +
        std::to_string(kWidth) + "\n";

    std::vector<std::uint8_t> bytes;
    bytes.reserve(header.size() + static_cast<std::size_t>(kWidth * kHeight * 4));
    bytes.insert(bytes.end(), header.begin(), header.end());

    // Sun direction: elevation ~38 deg, azimuth ~35 deg.
    const double sunElev = 38.0 * kPi / 180.0;
    const double sunAzim = 35.0 * kPi / 180.0;
    const double sunX = std::cos(sunElev) * std::cos(sunAzim);
    const double sunY = std::sin(sunElev);
    const double sunZ = std::cos(sunElev) * std::sin(sunAzim);

    for (int y = 0; y < kHeight; ++y) {
        // v in [0, 1] from zenith (+Y) to nadir (-Y)
        const double v = (static_cast<double>(y) + 0.5) / static_cast<double>(kHeight);
        const double theta = v * kPi;
        const double sinTheta = std::sin(theta);
        const double dirY = std::cos(theta);

        for (int x = 0; x < kWidth; ++x) {
            const double u = (static_cast<double>(x) + 0.5) / static_cast<double>(kWidth);
            const double phi = (u - 0.5) * 2.0 * kPi;
            const double dirX = sinTheta * std::cos(phi);
            const double dirZ = sinTheta * std::sin(phi);

            float r = 0.0F;
            float g = 0.0F;
            float b = 0.0F;

            if (dirY >= 0.0) {
                const float t = static_cast<float>(std::pow(dirY, 0.55));
                // Horizon warm pale blue -> zenith crisp sky blue
                r = 0.95F * (1.0F - t) + 0.16F * t;
                g = 1.05F * (1.0F - t) + 0.42F * t;
                b = 1.25F * (1.0F - t) + 1.10F * t;

                // Soft solar aureole + bright solar disc
                const double cosSun =
                    std::clamp(dirX * sunX + dirY * sunY + dirZ * sunZ, -1.0, 1.0);
                const float halo = static_cast<float>(std::pow(std::max(0.0, cosSun), 32.0));
                const float disc = cosSun > 0.9985 ? 18.0F : 0.0F;
                r += 1.4F * halo + 1.00F * disc;
                g += 1.1F * halo + 0.94F * disc;
                b += 0.7F * halo + 0.82F * disc;
            } else {
                // Ground hemisphere: soft neutral-warm bounce darkening toward nadir
                const float gnd = static_cast<float>(std::clamp(-dirY, 0.0, 1.0));
                r = 0.34F * (1.0F - 0.55F * gnd);
                g = 0.32F * (1.0F - 0.55F * gnd);
                b = 0.28F * (1.0F - 0.55F * gnd);
            }

            std::uint8_t rgbe[4]{};
            EncodeRgbePixel(r, g, b, rgbe);
            bytes.insert(bytes.end(), rgbe, rgbe + 4);
        }
    }
    return bytes;
}

fs::path ResolveProjectAssetPath(const fs::path& projectRoot, std::string_view contentPath) {
    return projectRoot / fs::u8path(std::string(contentPath));
}

} // namespace

bool IsSupportedEnvironmentExtension(const fs::path& path) {
    const std::string ext = ToLowerAscii(path.extension().string());
    return ext == ".hdr" || ext == ".exr";
}

Core::RuntimeResult ImportEnvironment(const ImportOptions& options, ImportReport& outReport) {
    std::string destContentDir;
    if (const auto r = NormalizeContentDir(options.destContentDir, destContentDir); !r) {
        return r;
    }

    std::vector<std::uint8_t> sourceBytes;
    if (const auto r = ReadFileBytes(options.sourcePath, sourceBytes); !r) {
        return r;
    }

    HAF::JetEnvSourceEncoding encoding = HAF::JetEnvSourceEncoding::Hdr;
    if (const auto r = DetectSourceEncoding(options.sourcePath, sourceBytes, encoding); !r) {
        return r;
    }

    std::string importSource;
    if (const auto r =
            MakeImportSourceString(options.sourcePath, options.projectRoot, importSource);
        !r) {
        return r;
    }

    const std::string stem = SanitizeAsciiName(options.sourcePath.stem().string(), "Environment");
    const std::string envContentPath = JoinContentPath(destContentDir, stem + ".jetenv");
    const fs::path fullOutputPath = ResolveProjectAssetPath(options.projectRoot, envContentPath);

    if (const auto r = CheckOutputCollision(fullOutputPath, envContentPath, options.overwrite);
        !r) {
        return r;
    }

    HAF::JetEnvData env{};
    env.assetId = GenerateAssetId();
    env.sourceEncoding = encoding;
    env.iblSizeDesktop = 128;
    env.iblSizeMobile = 128;
    env.skyboxSizeDesktop = 1024;
    env.skyboxSizeMobile = 512;
    env.defaultIntensityLux = 30000.0F;
    env.importSource = std::move(importSource);
    env.sourceBytes = std::move(sourceBytes);

    std::vector<std::uint8_t> encoded;
    if (const auto r = HAF::EncodeJetEnv(env, encoded); !r) {
        return r;
    }

    if (const auto r = WriteFileBytesAtomic(fullOutputPath, encoded); !r) {
        return r;
    }

    outReport.primaryAssetPath = envContentPath;
    outReport.emittedAssets.push_back(envContentPath);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ReimportEnvironmentFile(const ReimportOptions& options,
                                            const std::string& assetContentPath,
                                            ReimportReport& outReport) {
    const fs::path fullAssetPath = ResolveProjectAssetPath(options.projectRoot, assetContentPath);
    std::vector<std::uint8_t> existingBytes;
    if (const auto r = ReadFileBytes(fullAssetPath, existingBytes); !r) {
        return r;
    }

    HAF::JetEnvData existing{};
    if (const auto r =
            HAF::DecodeJetEnv({existingBytes.data(), existingBytes.size()}, existing);
        !r) {
        return r;
    }

    fs::path sourcePath = options.sourceOverride;
    std::string importSource = existing.importSource;
    if (sourcePath.empty()) {
        if (existing.importSource.empty()) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        ".jetenv has empty importSource; pass --source <file>.");
        }
        sourcePath = ResolveImportSourcePath(existing.importSource, options.projectRoot);
    } else {
        if (const auto r = MakeImportSourceString(sourcePath, options.projectRoot, importSource);
            !r) {
            return r;
        }
    }

    std::vector<std::uint8_t> newSourceBytes;
    if (const auto r = ReadFileBytes(sourcePath, newSourceBytes); !r) {
        return r;
    }

    HAF::JetEnvSourceEncoding encoding = HAF::JetEnvSourceEncoding::Hdr;
    if (const auto r = DetectSourceEncoding(sourcePath, newSourceBytes, encoding); !r) {
        return r;
    }

    HAF::JetEnvData updated = existing; // Preserves assetId and size/intensity settings!
    updated.sourceEncoding = encoding;
    updated.importSource = std::move(importSource);
    updated.sourceBytes = std::move(newSourceBytes);

    std::vector<std::uint8_t> encoded;
    if (const auto r = HAF::EncodeJetEnv(updated, encoded); !r) {
        return r;
    }
    if (const auto r = WriteFileBytesAtomic(fullAssetPath, encoded); !r) {
        return r;
    }

    outReport.updatedAssets.push_back(assetContentPath);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult GenerateDefaultEnvironment(const fs::path& outputPath) {
    // Fixed deterministic AssetId for Engine/Content/Environments/DefaultDaylight.jetenv.
    static constexpr std::array<std::uint8_t, 16> kDefaultDaylightId = {
        0xD4u, 0xA1u, 0x7Eu, 0x01u, 0x4Au, 0x45u, 0x54u, 0x45u,
        0x4Eu, 0x56u, 0x44u, 0x41u, 0x59u, 0x30u, 0x30u, 0x31u};

    HAF::JetEnvData env{};
    env.assetId.bytes = kDefaultDaylightId;
    env.sourceEncoding = HAF::JetEnvSourceEncoding::Hdr;
    env.iblSizeDesktop = 128;
    env.iblSizeMobile = 128;
    env.skyboxSizeDesktop = 1024;
    env.skyboxSizeMobile = 512;
    env.defaultIntensityLux = 30000.0F;
    env.importSource = "builtin://DefaultDaylight";
    env.sourceBytes = BuildDeterministicDaylightHdr();

    std::vector<std::uint8_t> encoded;
    if (const auto r = HAF::EncodeJetEnv(env, encoded); !r) {
        return r;
    }
    return WriteFileBytesAtomic(outputPath, encoded);
}

} // namespace JetEngine::AssetCooker
