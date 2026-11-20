#include "PlatformPackagedBytes.h"

#include <android/asset_manager.h>

#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>
#include <string>

namespace JetEngine::Platform {
namespace {

constexpr std::size_t kReadChunkBytes = 64 * 1024;

Core::RuntimeResult Failed(Core::RuntimeResultCode code, const char* message) {
    return Core::RuntimeResult::Failure(code,
                                        "Platform.AndroidByteSource",
                                        message,
                                        Core::RuntimeResultSeverity::Recoverable);
}

struct AndroidByteSourceContext final {
    AAssetManager* assetManager = nullptr;
    std::string rootPrefix;
    bool validRoot = false;
};

void DeleteAndroidContext(void* ptr) {
    delete static_cast<AndroidByteSourceContext*>(ptr);
}

bool EqualsIgnoreCaseAscii(char a, char b) noexcept {
    const char la = (a >= 'A' && a <= 'Z') ? static_cast<char>(a - 'A' + 'a') : a;
    const char lb = (b >= 'A' && b <= 'Z') ? static_cast<char>(b - 'A' + 'a') : b;
    return la == lb;
}

const char* StripOptionalPrefix(const char* relativePath, const std::string& prefix) noexcept {
    const std::size_t prefixLen = prefix.size();
    const std::size_t len = std::strlen(relativePath);
    if (prefixLen > 0 && len > prefixLen + 1 && relativePath[prefixLen] == '/') {
        bool matches = true;
        for (std::size_t i = 0; i < prefixLen; ++i) {
            if (!EqualsIgnoreCaseAscii(relativePath[i], prefix[i])) {
                matches = false;
                break;
            }
        }
        if (matches) {
            return relativePath + prefixLen + 1;
        }
    }
    return relativePath;
}

Core::RuntimeResult ReadAndroidPackagedRange(void* rawContext,
                                             const char* relativePath,
                                             std::uint64_t offset,
                                             std::uint8_t* destination,
                                             std::size_t count,
                                             const std::atomic_bool& cancelled) {
    if (cancelled.load(std::memory_order_acquire)) {
        return Failed(Core::RuntimeResultCode::Cancelled, "Read cancelled before open.");
    }
    if (rawContext == nullptr || !IsPortablePackagedPath(relativePath) ||
        (count > 0 && destination == nullptr)) {
        return Failed(Core::RuntimeResultCode::InvalidArgument, "Invalid packaged read arguments.");
    }

    const auto& ctx = *static_cast<const AndroidByteSourceContext*>(rawContext);
    if (ctx.assetManager == nullptr || !ctx.validRoot) {
        return Failed(Core::RuntimeResultCode::InitializationFailed,
                      "Android AAssetManager or cooked root is unavailable.");
    }

    const char* innerRelative = StripOptionalPrefix(relativePath, ctx.rootPrefix);
    if (!IsPortablePackagedPath(innerRelative)) {
        return Failed(Core::RuntimeResultCode::InvalidArgument, "Invalid cooked relative path.");
    }

    std::string assetPath = ctx.rootPrefix;
    assetPath.push_back('/');
    assetPath.append(innerRelative);
    if (!IsPortablePackagedPath(assetPath.c_str())) {
        return Failed(Core::RuntimeResultCode::InvalidArgument,
                      "Resolved asset path violates portable packaged path contract.");
    }

    struct AssetGuard final {
        AAsset* value = nullptr;
        ~AssetGuard() {
            if (value != nullptr) {
                AAsset_close(value);
            }
        }
    } asset;

    asset.value = AAssetManager_open(ctx.assetManager, assetPath.c_str(), AASSET_MODE_RANDOM);
    if (asset.value == nullptr) {
        return Failed(Core::RuntimeResultCode::NotFound, "Packaged APK asset not found.");
    }

    const off64_t assetLength = AAsset_getLength64(asset.value);
    if (assetLength < 0) {
        return Failed(Core::RuntimeResultCode::IoFailure, "AAsset_getLength64 failed.");
    }
    const auto totalBytes = static_cast<std::uint64_t>(assetLength);
    if (offset > totalBytes || count > totalBytes - offset ||
        offset > static_cast<std::uint64_t>(std::numeric_limits<off64_t>::max())) {
        return Failed(Core::RuntimeResultCode::IoFailure, "Requested range exceeds asset size.");
    }

    const off64_t sought = AAsset_seek64(asset.value, static_cast<off64_t>(offset), SEEK_SET);
    if (sought != static_cast<off64_t>(offset)) {
        return Failed(Core::RuntimeResultCode::IoFailure, "AAsset_seek64 failed.");
    }

    std::size_t consumed = 0;
    while (consumed < count) {
        if (cancelled.load(std::memory_order_acquire)) {
            return Failed(Core::RuntimeResultCode::Cancelled, "Read cancelled during transfer.");
        }
        const std::size_t chunk = std::min<std::size_t>(count - consumed, kReadChunkBytes);
        const int bytesRead = AAsset_read(asset.value, destination + consumed, chunk);
        if (bytesRead <= 0 || static_cast<std::size_t>(bytesRead) > chunk) {
            return Failed(Core::RuntimeResultCode::IoFailure,
                          "AAsset_read failed or hit early EOF.");
        }
        consumed += static_cast<std::size_t>(bytesRead);
    }

    return Core::RuntimeResult::Success();
}

} // namespace

Core::Owned<PlatformByteReadWorker> CreatePlatformPackagedByteSource(
    PlatformByteSourceLimits limits,
    const char* rootDirectory,
    void* platformContext) {
    auto* ctx = new AndroidByteSourceContext{};
    ctx->assetManager = static_cast<AAssetManager*>(platformContext);

    if (rootDirectory == nullptr || *rootDirectory == '\0') {
        ctx->rootPrefix = "Cooked";
        ctx->validRoot = true;
    } else {
        std::string trimmed(rootDirectory);
        while (!trimmed.empty() && trimmed.back() == '/') {
            trimmed.pop_back();
        }
        if (IsPortablePackagedPath(trimmed.c_str())) {
            ctx->rootPrefix = std::move(trimmed);
            ctx->validRoot = true;
        } else {
            ctx->validRoot = false;
        }
    }

    return std::make_unique<PlatformByteReadWorker>(limits,
                                                    &ReadAndroidPackagedRange,
                                                    ctx,
                                                    &DeleteAndroidContext);
}

} // namespace JetEngine::Platform
