#include "HostAssetPaths.h"

namespace JetEngine::HostAssetFormat {

namespace {

constexpr std::string_view kContentPrefix = "Content/";
constexpr std::string_view kMaterialExtension = ".jetmat";
constexpr std::string_view kTextureExtension = ".jettex";

[[nodiscard]] bool IsPortablePathChar(unsigned char ch) noexcept {
    return (ch >= 'a' && ch <= 'z') ||
           (ch >= 'A' && ch <= 'Z') ||
           (ch >= '0' && ch <= '9') ||
           ch == '.' || ch == '_' || ch == '-';
}

} // namespace

bool IsValidImportSource(std::string_view importSource) noexcept {
    if (importSource.empty()) {
        return true;
    }
    if (importSource.size() > kMaxImportSourceBytes) {
        return false;
    }
    for (char c : importSource) {
        const auto ch = static_cast<unsigned char>(c);
        if (ch < 0x20u || ch == 0x7Fu || ch == '\\') {
            return false;
        }
    }
    return true;
}

bool IsValidContentAssetPath(std::string_view path, std::string_view requiredExtension) noexcept {
    if (path.empty() || path.size() > kMaxContentAssetPathBytes) {
        return false;
    }
    if (path.size() <= kContentPrefix.size() + requiredExtension.size()) {
        return false;
    }
    if (path.substr(0, kContentPrefix.size()) != kContentPrefix) {
        return false;
    }
    if (path.substr(path.size() - requiredExtension.size()) != requiredExtension) {
        return false;
    }

    // Validate every path segment: non-empty, not "." or "..", portable ASCII chars only.
    std::size_t segmentStart = 0;
    for (std::size_t i = 0; i <= path.size(); ++i) {
        if (i == path.size() || path[i] == '/') {
            const std::size_t segmentLen = i - segmentStart;
            if (segmentLen == 0) {
                return false;
            }
            const std::string_view seg = path.substr(segmentStart, segmentLen);
            if (seg == "." || seg == "..") {
                return false;
            }
            if (i == path.size()) {
                // Final segment must have a non-empty stem before requiredExtension.
                if (segmentLen <= requiredExtension.size()) {
                    return false;
                }
            }
            segmentStart = i + 1;
        } else if (!IsPortablePathChar(static_cast<unsigned char>(path[i]))) {
            return false;
        }
    }
    return true;
}

bool IsValidContentMaterialPath(std::string_view path) noexcept {
    return IsValidContentAssetPath(path, kMaterialExtension);
}

bool IsValidContentTexturePath(std::string_view path) noexcept {
    return IsValidContentAssetPath(path, kTextureExtension);
}

} // namespace JetEngine::HostAssetFormat
