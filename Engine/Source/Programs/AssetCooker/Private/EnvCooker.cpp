#include "EnvCooker.h"

#include "CookedPayload.h"
#include "ImportCommon.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <process.h>
#endif

namespace JetEngine::AssetCooker {
namespace {

namespace A = JetEngine::Asset;
namespace HAF = JetEngine::HostAssetFormat;
namespace fs = std::filesystem;

constexpr std::uint32_t kGlR11fG11fB10f = 0x8C3Au;
constexpr std::uint8_t kKtx1Magic[12] = {0xAB, 0x4B, 0x54, 0x58, 0x20, 0x31,
                                         0x31, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A};

struct ScopedTempDir final {
    fs::path path;

    ScopedTempDir() = default;
    ~ScopedTempDir() {
        if (!path.empty()) {
            std::error_code ec;
            fs::remove_all(path, ec);
        }
    }
    ScopedTempDir(const ScopedTempDir&) = delete;
    ScopedTempDir& operator=(const ScopedTempDir&) = delete;
};

Core::RuntimeResult CreateScopedTempDir(ScopedTempDir& outDir) {
    static std::atomic<std::uint64_t> sCounter{0};
    const std::uint64_t seq = ++sCounter;
    std::error_code ec;
    const fs::path base = fs::temp_directory_path(ec);
    if (ec) {
        return Fail(Core::RuntimeResultCode::IoFailure, "Failed to query temp directory.");
    }
#ifdef _WIN32
    const std::uint32_t pid = static_cast<std::uint32_t>(_getpid());
#else
    const std::uint32_t pid = 0;
#endif
    const fs::path candidate =
        base / ("jet_envcook_" + std::to_string(pid) + "_" + std::to_string(seq));
    fs::remove_all(candidate, ec);
    ec.clear();
    fs::create_directories(candidate, ec);
    if (ec) {
        return Fail(Core::RuntimeResultCode::IoFailure,
                    "Failed to create temp directory: " + candidate.string());
    }
    outDir.path = candidate;
    return Core::RuntimeResult::Success();
}

#ifdef _WIN32
std::wstring QuoteWinArg(const std::wstring& arg) {
    if (arg.empty()) {
        return L"\"\"";
    }
    if (arg.find_first_of(L" \t\"") == std::wstring::npos) {
        return arg;
    }
    std::wstring out;
    out.push_back(L'"');
    for (auto it = arg.begin(); it != arg.end(); ++it) {
        std::size_t backslashes = 0;
        while (it != arg.end() && *it == L'\\') {
            ++backslashes;
            ++it;
        }
        if (it == arg.end()) {
            out.append(backslashes * 2, L'\\');
            break;
        }
        if (*it == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
        } else {
            out.append(backslashes, L'\\');
            out.push_back(*it);
        }
    }
    out.push_back(L'"');
    return out;
}

Core::RuntimeResult RunCmgenProcess(const fs::path& exePath,
                                    const std::vector<std::wstring>& args) {
    std::vector<std::wstring> quotedArgs;
    quotedArgs.reserve(1 + args.size());
    quotedArgs.push_back(QuoteWinArg(exePath.wstring()));
    for (const auto& arg : args) {
        quotedArgs.push_back(QuoteWinArg(arg));
    }

    std::vector<const wchar_t*> argv;
    argv.reserve(quotedArgs.size() + 1);
    for (const auto& s : quotedArgs) {
        argv.push_back(s.c_str());
    }
    argv.push_back(nullptr);

    const std::intptr_t exitCode = _wspawnv(_P_WAIT, exePath.wstring().c_str(), argv.data());
    if (exitCode < 0) {
        return Fail(Core::RuntimeResultCode::IoFailure,
                    "Failed to launch cmgen process: " + exePath.string());
    }
    if (exitCode != 0) {
        return Fail(Core::RuntimeResultCode::IoFailure,
                    "cmgen exited with non-zero status (" + std::to_string(exitCode) + ").");
    }
    return Core::RuntimeResult::Success();
}
#else
Core::RuntimeResult RunCmgenProcess(const fs::path&, const std::vector<std::wstring>&) {
    return Fail(Core::RuntimeResultCode::Unsupported, "cmgen host execution requires Windows.");
}
#endif

std::uint32_t ReadU32(const std::uint8_t* p) noexcept {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) |
           (std::uint32_t(p[3]) << 24);
}

void AppendU32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::uint8_t>((v >> (i * 8)) & 0xFFu));
    }
}

void AppendU64(std::vector<std::uint8_t>& out, std::uint64_t v) {
    for (unsigned i = 0; i < 8; ++i) {
        out.push_back(static_cast<std::uint8_t>((v >> (i * 8)) & 0xFFu));
    }
}

void AppendF32(std::vector<std::uint8_t>& out, float v) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    AppendU32(out, bits);
}

Core::RuntimeResult ParseKtx1Cubemap(
    const std::vector<std::uint8_t>& ktx, std::uint32_t expectedSize, bool requireSh3,
    std::vector<std::uint8_t>& outMipsBytes, std::uint32_t& outMipCount,
    std::array<std::array<float, 3>, A::kCookedEnvSh3Count>* outSh3) {
    if (ktx.size() < 64) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "KTX1 file smaller than 64-byte header.");
    }
    if (std::memcmp(ktx.data(), kKtx1Magic, sizeof(kKtx1Magic)) != 0) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid KTX1 identifier.");
    }
    const std::uint32_t endianness = ReadU32(ktx.data() + 12);
    if (endianness != 0x04030201u) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Unsupported KTX1 endianness.");
    }
    const std::uint32_t glInternalFormat = ReadU32(ktx.data() + 28);
    const std::uint32_t pixelWidth = ReadU32(ktx.data() + 36);
    const std::uint32_t pixelHeight = ReadU32(ktx.data() + 40);
    const std::uint32_t numberOfFaces = ReadU32(ktx.data() + 52);
    const std::uint32_t numberOfMipmapLevels = ReadU32(ktx.data() + 56);
    const std::uint32_t bytesOfKeyValueData = ReadU32(ktx.data() + 60);

    if (glInternalFormat != kGlR11fG11fB10f) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "KTX1 glInternalFormat is not GL_R11F_G11F_B10F (0x8C3A).");
    }
    if (pixelWidth != expectedSize || pixelHeight != expectedSize || numberOfFaces != 6 ||
        numberOfMipmapLevels == 0) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "KTX1 cubemap dimensions/faces/mips do not match expected values.");
    }
    if (64ULL + bytesOfKeyValueData > ktx.size()) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "KTX1 key-value section out of bounds.");
    }

    bool foundSh = false;
    std::size_t kvOffset = 64;
    const std::size_t kvEnd = 64 + bytesOfKeyValueData;
    while (kvOffset + 4 <= kvEnd) {
        const std::uint32_t kvSize = ReadU32(ktx.data() + kvOffset);
        kvOffset += 4;
        if (kvOffset + kvSize > kvEnd) {
            return Fail(Core::RuntimeResultCode::DataInvalid, "KTX1 key-value entry truncated.");
        }
        const char* entry = reinterpret_cast<const char*>(ktx.data() + kvOffset);
        const char* nul = static_cast<const char*>(std::memchr(entry, '\0', kvSize));
        if (nul != nullptr && outSh3 != nullptr) {
            const std::string_view key(entry, static_cast<std::size_t>(nul - entry));
            if (key == "sh") {
                const std::size_t valueOffset = static_cast<std::size_t>((nul + 1) - entry);
                const std::size_t valueLen = kvSize - valueOffset;
                std::string valueStr(nul + 1, valueLen);
                std::istringstream iss(valueStr);
                bool allOk = true;
                for (std::size_t i = 0; i < A::kCookedEnvSh3Count && allOk; ++i) {
                    for (std::size_t c = 0; c < 3 && allOk; ++c) {
                        float v = 0.0F;
                        if (!(iss >> v) || !std::isfinite(v)) {
                            allOk = false;
                        } else {
                            (*outSh3)[i][c] = v;
                        }
                    }
                }
                if (allOk) {
                    foundSh = true;
                }
            }
        }
        const std::size_t padded = (kvSize + 3u) & ~std::size_t(3u);
        kvOffset += padded;
    }

    if (requireSh3 && !foundSh) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "KTX1 IBL cubemap is missing valid 'sh' 9xVec3 metadata.");
    }

    std::size_t cursor = kvEnd;
    std::vector<std::uint8_t> unpacked;
    for (std::uint32_t mip = 0; mip < numberOfMipmapLevels; ++mip) {
        if (cursor + 4 > ktx.size()) {
            return Fail(Core::RuntimeResultCode::DataInvalid, "KTX1 mip imageSize truncated.");
        }
        const std::uint32_t imageSize = ReadU32(ktx.data() + cursor);
        cursor += 4;
        const std::uint32_t dim = std::max<std::uint32_t>(1u, expectedSize >> mip);
        const std::uint64_t expectedFaceBytes = std::uint64_t(dim) * std::uint64_t(dim) * 4ULL;
        if (imageSize != expectedFaceBytes) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "KTX1 mip face byte size mismatch for R11G11B10F.");
        }
        const std::size_t facePadded = (imageSize + 3u) & ~std::size_t(3u);
        for (std::uint32_t face = 0; face < 6; ++face) {
            if (cursor + imageSize > ktx.size()) {
                return Fail(Core::RuntimeResultCode::DataInvalid, "KTX1 mip face data truncated.");
            }
            unpacked.insert(unpacked.end(), ktx.begin() + static_cast<std::ptrdiff_t>(cursor),
                            ktx.begin() + static_cast<std::ptrdiff_t>(cursor + imageSize));
            cursor += facePadded;
        }
    }

    outMipsBytes = std::move(unpacked);
    outMipCount = numberOfMipmapLevels;
    return Core::RuntimeResult::Success();
}

} // namespace

fs::path DiscoverCmgenExecutable(const fs::path& startDir) {
    if (const char* envPath = std::getenv("JET_CMGEN_PATH"); envPath && *envPath) {
        std::error_code ec;
        const fs::path candidate(envPath);
        if (fs::is_regular_file(candidate, ec)) {
            return candidate;
        }
    }

    std::error_code ec;
    fs::path dir = startDir.empty() ? fs::current_path(ec) : fs::weakly_canonical(startDir, ec);
    if (ec || dir.empty()) {
        return {};
    }

    for (int depth = 0; depth < 12; ++depth) {
        const fs::path foundationRoot = dir / "DerivedData" / "Foundation" / "Filament";
        if (fs::is_directory(foundationRoot, ec)) {
            // 1) Prefer staged DerivedData/Foundation/Filament/<HostCacheKey>/bin/cmgen.exe
            std::vector<fs::path> staged;
            for (const auto& entry : fs::directory_iterator(foundationRoot, ec)) {
                if (!entry.is_directory(ec)) {
                    continue;
                }
                const fs::path binCmgen = entry.path() / "bin" / "cmgen.exe";
                if (fs::is_regular_file(binCmgen, ec)) {
                    staged.push_back(binCmgen);
                }
            }
            if (!staged.empty()) {
                std::sort(staged.begin(), staged.end());
                return staged.front();
            }

            // 2) Fallback: _build/windows-x64-release-*/tools/cmgen/cmgen.exe, then debug
            const fs::path buildRoot = foundationRoot / "_build";
            if (fs::is_directory(buildRoot, ec)) {
                std::vector<fs::path> releaseCandidates;
                std::vector<fs::path> debugCandidates;
                for (const auto& entry : fs::directory_iterator(buildRoot, ec)) {
                    if (!entry.is_directory(ec)) {
                        continue;
                    }
                    const fs::path tool = entry.path() / "tools" / "cmgen" / "cmgen.exe";
                    if (!fs::is_regular_file(tool, ec)) {
                        continue;
                    }
                    const std::string name = ToLowerAscii(entry.path().filename().string());
                    if (name.find("release") != std::string::npos) {
                        releaseCandidates.push_back(tool);
                    } else {
                        debugCandidates.push_back(tool);
                    }
                }
                if (!releaseCandidates.empty()) {
                    std::sort(releaseCandidates.begin(), releaseCandidates.end());
                    return releaseCandidates.front();
                }
                if (!debugCandidates.empty()) {
                    std::sort(debugCandidates.begin(), debugCandidates.end());
                    return debugCandidates.front();
                }
            }
        }
        const fs::path parent = dir.parent_path();
        if (parent == dir) {
            break;
        }
        dir = parent;
    }
    return {};
}

Core::RuntimeResult CookEnvironmentData(const HAF::JetEnvData& env, const EnvCookOptions& options,
                                        CookedEnvironmentOutput& outCooked) {
    if (const auto r = HAF::ValidateJetEnv(env); !r) {
        return r;
    }
    if (options.platform != "Windows" && options.platform != "Android") {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "EnvCooker platform must be 'Windows' or 'Android'.");
    }
    if (!options.profile.empty() && options.profile != "Desktop" && options.profile != "Mobile") {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "EnvCooker profile must be 'Desktop' or 'Mobile'.");
    }

    fs::path cmgenExe = options.cmgenPath;
    if (cmgenExe.empty()) {
        cmgenExe = DiscoverCmgenExecutable();
    }
    std::error_code ec;
    if (cmgenExe.empty() || !fs::is_regular_file(cmgenExe, ec)) {
        return Fail(Core::RuntimeResultCode::NotFound,
                    "cmgen.exe not found (set --cmgen, JET_CMGEN_PATH, or build Filament foundation).");
    }

    const bool isMobile =
        options.profile.empty() ? (options.platform == "Android") : (options.profile == "Mobile");
    const std::uint32_t iblSize =
        options.iblSizeOverride != 0 ? options.iblSizeOverride
                                     : (isMobile ? env.iblSizeMobile : env.iblSizeDesktop);
    const std::uint32_t skyboxSize =
        options.skyboxSizeOverride != 0 ? options.skyboxSizeOverride
                                        : (isMobile ? env.skyboxSizeMobile : env.skyboxSizeDesktop);
    const std::uint32_t iblSamples = options.iblSamples != 0 ? options.iblSamples : 1024u;

    ScopedTempDir tempDir{};
    if (const auto r = CreateScopedTempDir(tempDir); !r) {
        return r;
    }

    const std::string ext =
        (env.sourceEncoding == HAF::JetEnvSourceEncoding::Exr) ? ".exr" : ".hdr";
    const fs::path inputFile = tempDir.path / ("input" + ext);
    if (const auto r = WriteFileBytes(inputFile, env.sourceBytes); !r) {
        return r;
    }

    const fs::path iblDir = tempDir.path / "ibl";
    const fs::path skyDir = tempDir.path / "sky";

    // Pass 1: IBL prefiltered mip chain + SH3 metadata
    {
        const std::vector<std::wstring> args = {
            L"-q",
            L"--format=ktx",
            L"--size=" + std::to_wstring(iblSize),
            L"--ibl-samples=" + std::to_wstring(iblSamples),
            L"--deploy=" + iblDir.wstring(),
            inputFile.wstring()};
        if (const auto r = RunCmgenProcess(cmgenExe, args); !r) {
            return r;
        }
    }

    // Pass 2: High-resolution mirrored skybox cubemap
    {
        const std::vector<std::wstring> args = {
            L"-q",
            L"--format=ktx",
            L"--size=" + std::to_wstring(skyboxSize),
            L"--extract=" + skyDir.wstring(),
            inputFile.wstring()};
        if (const auto r = RunCmgenProcess(cmgenExe, args); !r) {
            return r;
        }
    }

    std::vector<std::uint8_t> iblKtxBytes;
    if (const auto r = ReadFileBytes(iblDir / "ibl_ibl.ktx", iblKtxBytes); !r) {
        return Fail(Core::RuntimeResultCode::IoFailure,
                    "cmgen did not produce expected ibl_ibl.ktx.");
    }
    std::vector<std::uint8_t> skyKtxBytes;
    if (const auto r = ReadFileBytes(skyDir / "sky_skybox.ktx", skyKtxBytes); !r) {
        return Fail(Core::RuntimeResultCode::IoFailure,
                    "cmgen did not produce expected sky_skybox.ktx.");
    }

    std::vector<std::uint8_t> iblRawMips;
    std::uint32_t iblMipCount = 0;
    std::array<std::array<float, 3>, A::kCookedEnvSh3Count> sh3{};
    if (const auto r =
            ParseKtx1Cubemap(iblKtxBytes, iblSize, true, iblRawMips, iblMipCount, &sh3);
        !r) {
        return r;
    }

    std::vector<std::uint8_t> skyRawFaces;
    std::uint32_t skyMipCount = 0;
    if (const auto r =
            ParseKtx1Cubemap(skyKtxBytes, skyboxSize, false, skyRawFaces, skyMipCount, nullptr);
        !r) {
        return r;
    }
    const std::size_t expectedSkyBytes =
        static_cast<std::size_t>(6ULL * skyboxSize * skyboxSize * 4ULL);
    if (skyRawFaces.size() < expectedSkyBytes) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Skybox KTX1 mip 0 size mismatch.");
    }
    skyRawFaces.resize(expectedSkyBytes);

    // Build 4 canonical chunks
    std::vector<std::uint8_t> infoChunk;
    infoChunk.reserve(A::kCookedEnvInfoByteSize);
    AppendU32(infoChunk, A::kCookedEnvFormatR11G11B10F);
    AppendU32(infoChunk, iblSize);
    AppendU32(infoChunk, iblMipCount);
    AppendU32(infoChunk, skyboxSize);
    AppendF32(infoChunk, env.defaultIntensityLux);
    AppendU32(infoChunk, 0u);

    std::vector<std::uint8_t> sh3Chunk;
    sh3Chunk.reserve(A::kCookedEnvSh3ByteSize);
    for (std::size_t i = 0; i < A::kCookedEnvSh3Count; ++i) {
        for (std::size_t c = 0; c < 3; ++c) {
            AppendF32(sh3Chunk, sh3[i][c]);
        }
    }

    // Compute deterministic ContentKey over payload chunks + format domain
    std::vector<std::uint8_t> keyInput;
    const std::string domain = "JetEngineAssetCooker/3/Env/" + options.platform + "/";
    keyInput.insert(keyInput.end(), domain.begin(), domain.end());
    keyInput.insert(keyInput.end(), infoChunk.begin(), infoChunk.end());
    keyInput.insert(keyInput.end(), sh3Chunk.begin(), sh3Chunk.end());
    keyInput.insert(keyInput.end(), iblRawMips.begin(), iblRawMips.end());
    keyInput.insert(keyInput.end(), skyRawFaces.begin(), skyRawFaces.end());
    const A::ContentKey contentKey = A::ComputeSha256({keyInput.data(), keyInput.size()});

    // Pack JETCOOK3 envelope
    const std::size_t headerAndTable = 96 + 4 * 32;
    const std::size_t infoOff = headerAndTable;
    const std::size_t shOff = infoOff + infoChunk.size();
    const std::size_t iblOff = shOff + sh3Chunk.size();
    const std::size_t skyOff = iblOff + iblRawMips.size();
    const std::size_t totalBytes = skyOff + skyRawFaces.size();

    std::vector<std::uint8_t> payload;
    payload.reserve(totalBytes);
    const char magic[8] = {'J', 'E', 'T', 'C', 'O', 'O', 'K', '3'};
    payload.insert(payload.end(), magic, magic + 8);
    AppendU32(payload, A::kCookedEnvelopeVersion3);
    AppendU32(payload, 96u);
    payload.insert(payload.end(), env.assetId.bytes.begin(), env.assetId.bytes.end());
    payload.insert(payload.end(), contentKey.bytes.begin(), contentKey.bytes.end());
    AppendU64(payload, static_cast<std::uint64_t>(totalBytes));
    AppendU64(payload, 96ULL);
    AppendU32(payload, 4u);
    AppendU32(payload, static_cast<std::uint32_t>(A::AssetKind::Environment));
    AppendU64(payload, 0ULL);

    auto AppendChunkEntry = [&](std::uint32_t tag, std::uint32_t count, std::uint64_t offset,
                                std::uint64_t length, std::uint32_t stride, std::uint32_t aux) {
        AppendU32(payload, tag);
        AppendU32(payload, count);
        AppendU64(payload, offset);
        AppendU64(payload, length);
        AppendU32(payload, stride);
        AppendU32(payload, aux);
    };
    AppendChunkEntry(A::kChunkTagEnvInfo, 1u, infoOff, infoChunk.size(),
                     static_cast<std::uint32_t>(A::kCookedEnvInfoByteSize), 0u);
    AppendChunkEntry(A::kChunkTagEnvSh3, static_cast<std::uint32_t>(A::kCookedEnvSh3Count), shOff,
                     sh3Chunk.size(), 12u, 0u);
    AppendChunkEntry(A::kChunkTagEnvIblMips, iblMipCount * 6u, iblOff, iblRawMips.size(), 4u,
                     iblSize);
    AppendChunkEntry(A::kChunkTagEnvSkybox, 6u, skyOff, skyRawFaces.size(), 4u, skyboxSize);

    payload.insert(payload.end(), infoChunk.begin(), infoChunk.end());
    payload.insert(payload.end(), sh3Chunk.begin(), sh3Chunk.end());
    payload.insert(payload.end(), iblRawMips.begin(), iblRawMips.end());
    payload.insert(payload.end(), skyRawFaces.begin(), skyRawFaces.end());

    const A::ContentKey digest = A::ComputeSha256({payload.data(), payload.size()});
    A::CookedPayloadDesc expected{};
    expected.id = env.assetId;
    expected.key = contentKey;
    expected.digest = digest;
    expected.kind = A::AssetKind::Environment;
    expected.byteSize = payload.size();

    A::CookedPayloadView validatedView{};
    A::CookedValidationLimits limits{};
    limits.maxPayloadBytes =
        isMobile ? (16ULL * 1024ULL * 1024ULL) : (64ULL * 1024ULL * 1024ULL);
    if (const auto r =
            A::ValidateCookedPayload({payload.data(), payload.size()}, expected, limits,
                                     validatedView);
        !r) {
        return Fail(r.Code(), "Self-validation of cooked environment failed: " + r.Message());
    }

    outCooked.id = env.assetId;
    outCooked.key = contentKey;
    outCooked.digest = digest;
    outCooked.byteSize = payload.size();
    outCooked.iblSize = iblSize;
    outCooked.iblMipCount = iblMipCount;
    outCooked.skyboxSize = skyboxSize;
    outCooked.bytes = std::move(payload);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult CookEnvironmentFileToJec(const fs::path& jetEnvPath,
                                             const fs::path& outputJecPath,
                                             const EnvCookOptions& options,
                                             CookedEnvironmentOutput& outCooked) {
    std::vector<std::uint8_t> rawBytes;
    if (const auto r = ReadFileBytes(jetEnvPath, rawBytes); !r) {
        return r;
    }
    HAF::JetEnvData env{};
    if (const auto r = HAF::DecodeJetEnv({rawBytes.data(), rawBytes.size()}, env); !r) {
        return r;
    }
    CookedEnvironmentOutput cooked{};
    if (const auto r = CookEnvironmentData(env, options, cooked); !r) {
        return r;
    }
    if (const auto r = WriteFileBytesAtomic(outputJecPath, cooked.bytes); !r) {
        return r;
    }
    outCooked = std::move(cooked);
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::AssetCooker
