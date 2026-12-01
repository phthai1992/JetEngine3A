#include "ImportCommon.h"

#include "HostAssetPaths.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <random>
#include <sstream>

namespace JetEngine::AssetCooker {

namespace fs = std::filesystem;

Core::RuntimeResult Fail(Core::RuntimeResultCode code, std::string_view message) {
    return Core::RuntimeResult::Failure(code, "AssetCooker.Import", std::string(message),
                                        Core::RuntimeResultSeverity::Recoverable);
}

Asset::AssetId GenerateAssetId() {
    std::random_device rng;
    Asset::AssetId id{};
    for (auto& byte : id.bytes) {
        byte = static_cast<std::uint8_t>(rng() & 0xFFu);
    }
    id.bytes[6] = static_cast<std::uint8_t>((id.bytes[6] & 0x0Fu) | 0x40u); // UUID v4
    id.bytes[8] = static_cast<std::uint8_t>((id.bytes[8] & 0x3Fu) | 0x80u); // RFC 4122 variant
    return id;
}

std::string SanitizeAsciiName(std::string_view raw, std::string_view fallback, std::size_t maxLen) {
    std::string out;
    out.reserve(std::min(raw.size(), maxLen));
    bool lastUnderscore = false;
    for (char ch : raw) {
        const auto uch = static_cast<unsigned char>(ch);
        if ((uch >= 'A' && uch <= 'Z') || (uch >= 'a' && uch <= 'z') ||
            (uch >= '0' && uch <= '9') || uch == '-') {
            out.push_back(ch);
            lastUnderscore = false;
        } else if (uch == '_' || uch == ' ' || uch == '.' || uch == '/' || uch == '\\') {
            if (!out.empty() && !lastUnderscore) {
                out.push_back('_');
                lastUnderscore = true;
            }
        }
        if (out.size() >= maxLen) {
            break;
        }
    }
    while (!out.empty() && (out.back() == '_' || out.back() == '-')) {
        out.pop_back();
    }
    while (!out.empty() && (out.front() == '_' || out.front() == '-')) {
        out.erase(out.begin());
    }
    if (out.empty()) {
        out.assign(fallback.substr(0, maxLen));
    }
    return out;
}

std::string NormalizeSlashes(std::string_view path) {
    std::string out(path);
    std::replace(out.begin(), out.end(), '\\', '/');
    return out;
}

std::string ToLowerAscii(std::string_view text) {
    std::string out(text);
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

namespace {

bool IsValidSegment(std::string_view seg) noexcept {
    if (seg.empty() || seg == "." || seg == "..") {
        return false;
    }
    for (char ch : seg) {
        const auto uch = static_cast<unsigned char>(ch);
        const bool ok = (uch >= 'A' && uch <= 'Z') || (uch >= 'a' && uch <= 'z') ||
                        (uch >= '0' && uch <= '9') || uch == '.' || uch == '_' || uch == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

} // namespace

Core::RuntimeResult NormalizeContentDir(std::string_view rawDest, std::string& outContentDir) {
    std::string norm = NormalizeSlashes(rawDest);
    while (!norm.empty() && norm.back() == '/') {
        norm.pop_back();
    }
    if (norm.empty()) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Destination directory cannot be empty.");
    }
    if (norm == "Content") {
        outContentDir = norm;
        return Core::RuntimeResult::Success();
    }
    if (norm.rfind("Content/", 0) != 0) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Destination must start with 'Content/' (or be 'Content').");
    }
    std::size_t pos = 8; // after "Content/"
    while (pos < norm.size()) {
        const std::size_t slash = norm.find('/', pos);
        const std::string_view seg = (slash == std::string::npos)
                                         ? std::string_view(norm).substr(pos)
                                         : std::string_view(norm).substr(pos, slash - pos);
        if (!IsValidSegment(seg)) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        "Destination contains invalid or unsafe path segment.");
        }
        if (slash == std::string::npos) {
            break;
        }
        pos = slash + 1;
    }
    if (norm.size() > HostAssetFormat::kMaxContentAssetPathBytes) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Destination path exceeds maximum length.");
    }
    outContentDir = std::move(norm);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult NormalizeContentAssetPath(std::string_view rawPath,
                                              std::string& outContentPath) {
    std::string norm = NormalizeSlashes(rawPath);
    if (norm.rfind("Content/", 0) != 0 || norm.size() <= 8 || norm.back() == '/') {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Asset path must be a portable 'Content/...' file path.");
    }
    std::size_t pos = 8;
    while (pos < norm.size()) {
        const std::size_t slash = norm.find('/', pos);
        const std::string_view seg = (slash == std::string::npos)
                                         ? std::string_view(norm).substr(pos)
                                         : std::string_view(norm).substr(pos, slash - pos);
        if (!IsValidSegment(seg)) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        "Asset path contains invalid or unsafe path segment.");
        }
        if (slash == std::string::npos) {
            break;
        }
        pos = slash + 1;
    }
    if (norm.size() > HostAssetFormat::kMaxContentAssetPathBytes) {
        return Fail(Core::RuntimeResultCode::InvalidArgument, "Asset path exceeds 260-byte limit.");
    }
    outContentPath = std::move(norm);
    return Core::RuntimeResult::Success();
}

std::string JoinContentPath(std::string_view dir, std::string_view filename) {
    std::string out(dir);
    if (!out.empty() && out.back() != '/') {
        out.push_back('/');
    }
    out.append(filename);
    return out;
}

Core::RuntimeResult MakeImportSourceString(const fs::path& sourcePath, const fs::path& projectRoot,
                                           std::string& outImportSource) {
    std::error_code ec;
    const fs::path absSource = fs::weakly_canonical(sourcePath, ec);
    const fs::path resolvedSource = ec ? fs::absolute(sourcePath, ec) : absSource;
    std::string result;
    if (!projectRoot.empty()) {
        std::error_code rootEc;
        const fs::path absRoot = fs::weakly_canonical(projectRoot, rootEc);
        const fs::path resolvedRoot = rootEc ? fs::absolute(projectRoot, rootEc) : absRoot;
        std::error_code relEc;
        const fs::path rel = fs::relative(resolvedSource, resolvedRoot, relEc);
        const std::string relStr = relEc ? std::string{} : NormalizeSlashes(rel.generic_string());
        if (!relStr.empty() && relStr.rfind("..", 0) != 0) {
            result = relStr;
        }
    }
    if (result.empty()) {
        result = NormalizeSlashes(resolvedSource.generic_string());
    }
    if (!HostAssetFormat::IsValidImportSource(result)) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Source path cannot be represented as a valid importSource.");
    }
    outImportSource = std::move(result);
    return Core::RuntimeResult::Success();
}

fs::path ResolveImportSourcePath(std::string_view importSource, const fs::path& projectRoot) {
    const fs::path raw(importSource);
    if (raw.is_absolute() || projectRoot.empty()) {
        return raw;
    }
    return projectRoot / raw;
}

Core::RuntimeResult ReadFileBytes(const fs::path& path, std::vector<std::uint8_t>& outBytes) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return Fail(Core::RuntimeResultCode::NotFound,
                    "Failed to open file for reading: " + path.string());
    }
    outBytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    if (in.bad()) {
        return Fail(Core::RuntimeResultCode::IoFailure,
                    "Failed while reading file: " + path.string());
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult WriteFileBytes(const fs::path& path, const std::vector<std::uint8_t>& bytes) {
    std::error_code ec;
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), ec);
        if (ec) {
            return Fail(Core::RuntimeResultCode::IoFailure,
                        "Failed to create parent directories for: " + path.string());
        }
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return Fail(Core::RuntimeResultCode::IoFailure,
                    "Failed to open file for writing: " + path.string());
    }
    if (!bytes.empty()) {
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
    }
    if (!out) {
        return Fail(Core::RuntimeResultCode::IoFailure,
                    "Failed while writing file: " + path.string());
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult WriteFileBytesAtomic(const fs::path& path,
                                         const std::vector<std::uint8_t>& bytes) {
    // WriteChanged semantics: skip rewrite if existing file already has identical bytes.
    {
        std::error_code existsEc;
        if (fs::exists(path, existsEc) && !existsEc) {
            std::vector<std::uint8_t> existing;
            if (ReadFileBytes(path, existing) && existing == bytes) {
                return Core::RuntimeResult::Success();
            }
        }
    }

    std::error_code ec;
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), ec);
        if (ec) {
            return Fail(Core::RuntimeResultCode::IoFailure,
                        "Failed to create parent directories for: " + path.string());
        }
    }

    static std::uint64_t sAtomicCounter = 0;
    const std::uint64_t seq = ++sAtomicCounter;
    fs::path tempPath = path;
    tempPath += ".tmp." + std::to_string(seq);

    {
        std::ofstream out(tempPath, std::ios::binary | std::ios::trunc);
        if (!out) {
            return Fail(Core::RuntimeResultCode::IoFailure,
                        "Failed to open temp file for writing: " + tempPath.string());
        }
        if (!bytes.empty()) {
            out.write(reinterpret_cast<const char*>(bytes.data()),
                      static_cast<std::streamsize>(bytes.size()));
        }
        out.flush();
        if (!out) {
            out.close();
            fs::remove(tempPath, ec);
            return Fail(Core::RuntimeResultCode::IoFailure,
                        "Failed while writing temp file: " + tempPath.string());
        }
    }

    fs::remove(path, ec);
    ec.clear();
    fs::rename(tempPath, path, ec);
    if (ec) {
        std::error_code rmEc;
        fs::remove(tempPath, rmEc);
        return Fail(Core::RuntimeResultCode::IoFailure,
                    "Failed to atomically rename temp file into place: " + path.string());
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ReadFileText(const fs::path& path, std::string& outText) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return Fail(Core::RuntimeResultCode::NotFound,
                    "Failed to open text file for reading: " + path.string());
    }
    outText.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    if (in.bad()) {
        return Fail(Core::RuntimeResultCode::IoFailure,
                    "Failed while reading text file: " + path.string());
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult WriteFileText(const fs::path& path, std::string_view text) {
    std::error_code ec;
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), ec);
        if (ec) {
            return Fail(Core::RuntimeResultCode::IoFailure,
                        "Failed to create parent directories for: " + path.string());
        }
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return Fail(Core::RuntimeResultCode::IoFailure,
                    "Failed to open text file for writing: " + path.string());
    }
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) {
        return Fail(Core::RuntimeResultCode::IoFailure,
                    "Failed while writing text file: " + path.string());
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult CheckOutputCollision(const fs::path& fullPath, std::string_view contentPath,
                                         bool overwrite) {
    std::error_code ec;
    if (!overwrite && fs::exists(fullPath, ec)) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Output asset already exists (pass --overwrite to replace): " +
                        std::string(contentPath));
    }
    return Core::RuntimeResult::Success();
}

std::string FormatTomlFloat(float value) {
    if (!std::isfinite(value)) {
        return "0.0";
    }
    if (value == 0.0f) {
        value = 0.0f; // eliminate -0.0
    }
    char buffer[64]{};
    const auto res = std::to_chars(buffer, buffer + sizeof(buffer), value);
    std::string result(buffer, static_cast<std::size_t>(res.ptr - buffer));
    if (result.find('.') == std::string::npos && result.find('e') == std::string::npos &&
        result.find('E') == std::string::npos) {
        result += ".0";
    }
    return result;
}

std::string FormatTomlString(std::string_view value) {
    bool canSingleQuote = true;
    for (char ch : value) {
        const auto uch = static_cast<unsigned char>(ch);
        if (ch == '\'' || uch < 0x20u || uch == 0x7Fu) {
            canSingleQuote = false;
            break;
        }
    }
    if (canSingleQuote) {
        std::string out;
        out.reserve(value.size() + 2);
        out.push_back('\'');
        out.append(value);
        out.push_back('\'');
        return out;
    }
    std::string out;
    out.reserve(value.size() + 4);
    out.push_back('"');
    for (char ch : value) {
        if (ch == '\\') {
            out += "\\\\";
        } else if (ch == '"') {
            out += "\\\"";
        } else {
            out.push_back(ch);
        }
    }
    out.push_back('"');
    return out;
}

} // namespace JetEngine::AssetCooker
