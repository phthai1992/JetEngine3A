#include "StartupConfigParser.h"
#include "HostFilePath.h"
#include "JetEnvCodec.h"
#include "JetMeshCodec.h"
#include "JetTexCodec.h"
#include "SourceDocumentParser.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <vector>
namespace JetEngine::SceneFramework::Host {
namespace {
std::string_view Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r'))
        s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r'))
        s.remove_suffix(1);
    return s;
}
std::string Lower(std::string s) {
    for (auto& c : s)
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    return s;
}
bool EndsWith(std::string_view s, std::string_view suffix) noexcept {
    return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
}
Core::RuntimeResult ReadBinaryFile(const std::filesystem::path& path,
                                   std::vector<std::uint8_t>& out,
                                   std::uint64_t maxBytes = 64ULL * 1024 * 1024) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(HostFilePath(path), ec);
    if (ec)
        return DocumentError(path.generic_string(), Core::RuntimeResultCode::NotFound);
    if (size > maxBytes)
        return DocumentError("Binary asset size cap", Core::RuntimeResultCode::CapacityExceeded);
    std::ifstream stream(HostFilePath(path), std::ios::binary);
    if (!stream)
        return DocumentError(path.generic_string(), Core::RuntimeResultCode::IoFailure);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (size &&
        !stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size))) {
        return DocumentError(path.generic_string(), Core::RuntimeResultCode::IoFailure);
    }
    out = std::move(bytes);
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult ReadBinaryPrefix(const std::filesystem::path& path, std::size_t maxHeaderBytes,
                                     std::vector<std::uint8_t>& outHeader,
                                     std::uint64_t& outTotalSize) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(HostFilePath(path), ec);
    if (ec)
        return DocumentError(path.generic_string(), Core::RuntimeResultCode::NotFound);
    const std::size_t toRead =
        static_cast<std::size_t>(std::min<std::uint64_t>(size, maxHeaderBytes));
    std::ifstream stream(HostFilePath(path), std::ios::binary);
    if (!stream)
        return DocumentError(path.generic_string(), Core::RuntimeResultCode::IoFailure);
    std::vector<std::uint8_t> bytes(toRead);
    if (toRead &&
        !stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(toRead))) {
        return DocumentError(path.generic_string(), Core::RuntimeResultCode::IoFailure);
    }
    outHeader = std::move(bytes);
    outTotalSize = size;
    return Core::RuntimeResult::Success();
}
} // namespace

bool PortableSourcePath(std::string_view path) noexcept {
    if (path.empty() || path.size() > HostAssetFormat::kMaxContentAssetPathBytes ||
        path.substr(0, 8) != "Content/" || !ValidUtf8(path))
        return false;
    std::size_t start = 0;
    while (start < path.size()) {
        auto end = path.find('/', start);
        if (end == std::string_view::npos)
            end = path.size();
        auto part = path.substr(start, end - start);
        if (part.empty() || part == "." || part == ".." || part.back() == '.' || part.back() == ' ')
            return false;
        for (unsigned char c : part) {
            if (c < 32 || c == 127 || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' ||
                c == '<' || c == '>' || c == '|')
                return false;
        }
        auto dot = part.find('.');
        auto base = part.substr(0, dot);
        char upper[5]{};
        if (base.size() <= 4) {
            for (std::size_t i = 0; i < base.size(); ++i)
                upper[i] = base[i] >= 'a' && base[i] <= 'z' ? char(base[i] - 'a' + 'A') : base[i];
            std::string_view b(upper, base.size());
            if (b == "CON" || b == "PRN" || b == "AUX" || b == "NUL" ||
                (b.size() == 4 && (b.substr(0, 3) == "COM" || b.substr(0, 3) == "LPT") &&
                 b[3] >= '0' && b[3] <= '9')) {
                return false;
            }
        }
        start = end + 1;
    }
    return path.back() != '/';
}

bool AssetKindFromPath(std::string_view path, Asset::AssetKind& outKind) noexcept {
    if (EndsWith(path, ".jetworld")) {
        outKind = Asset::AssetKind::WorldDocument;
        return true;
    }
    if (EndsWith(path, ".jetlevel")) {
        outKind = Asset::AssetKind::LevelDocument;
        return true;
    }
    if (EndsWith(path, ".jetmodel")) {
        outKind = Asset::AssetKind::ModelDocument;
        return true;
    }
    if (EndsWith(path, ".jetmesh")) {
        outKind = Asset::AssetKind::Mesh;
        return true;
    }
    if (EndsWith(path, ".jettex")) {
        outKind = Asset::AssetKind::Texture;
        return true;
    }
    if (EndsWith(path, ".jetmat")) {
        outKind = Asset::AssetKind::Material;
        return true;
    }
    if (EndsWith(path, ".jetenv")) {
        outKind = Asset::AssetKind::Environment;
        return true;
    }
    return false;
}

bool IsRawAssetExtension(std::string_view ext) noexcept {
    const std::string lower = Lower(std::string(ext));
    return lower == ".glb" || lower == ".gltf" || lower == ".png" || lower == ".jpg" ||
           lower == ".jpeg";
}

Core::RuntimeResult ParseStartupConfig(std::string_view text, StartupConfig& out) {
    if (text.substr(0, 3) == "\xef\xbb\xbf")
        text.remove_prefix(3);
    if (text.size() > 1024 * 1024 || !ValidUtf8(text))
        return DocumentError("Config/DefaultEngine.ini UTF-8/size");
    StartupConfig next;
    bool section = false, game = false, editor = false;
    while (!text.empty()) {
        auto end = text.find('\n');
        auto line = Trim(text.substr(0, end));
        if (end == std::string_view::npos)
            text = {};
        else
            text.remove_prefix(end + 1);
        if (line.empty() || line[0] == '#' || line[0] == ';')
            continue;
        if (line[0] == '[') {
            if (section || (line != "[Worlds]" && line != "[Levels]"))
                return DocumentError("Config unknown/duplicate section");
            next.levelRoot = line == "[Levels]";
            section = true;
            continue;
        }
        auto equal = line.find('=');
        if (!section || equal == std::string_view::npos)
            return DocumentError("Config [Worlds] key=value");
        auto key = Trim(line.substr(0, equal)), path = Trim(line.substr(equal + 1));
        if (!PortableSourcePath(path) || path.size() < 9 ||
            path.substr(path.size() - 9) != (next.levelRoot ? ".jetlevel" : ".jetworld")) {
            return DocumentError("Config root path");
        }
        if (key == (next.levelRoot ? "GameDefaultLevel" : "GameDefaultWorld") && !game) {
            game = true;
            (next.levelRoot ? next.gameDefaultLevel : next.gameDefaultWorld) = path;
        } else if (key == (next.levelRoot ? "EditorStartupLevel" : "EditorStartupWorld") &&
                   !editor) {
            editor = true;
            (next.levelRoot ? next.editorStartupLevel : next.editorStartupWorld) = path;
        } else {
            return DocumentError("Config unknown/duplicate key");
        }
    }
    if (!section || !game)
        return DocumentError("Config missing game default root");
    out = std::move(next);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ReadText(const std::filesystem::path& path, std::string& out) {
    std::error_code ec;
    auto size = std::filesystem::file_size(HostFilePath(path), ec);
    if (ec)
        return DocumentError(path.generic_string(), Core::RuntimeResultCode::NotFound);
    if (size > 1024 * 1024)
        return DocumentError("Source 1 MiB limit");
    std::ifstream stream(HostFilePath(path), std::ios::binary);
    if (!stream)
        return DocumentError(path.generic_string(), Core::RuntimeResultCode::IoFailure);
    std::string bytes(static_cast<std::size_t>(size), '\0');
    if (size && !stream.read(bytes.data(), static_cast<std::streamsize>(size))) {
        return DocumentError(path.generic_string(), Core::RuntimeResultCode::IoFailure);
    }
    out = std::move(bytes);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult CheckedPath(const std::filesystem::path& root, std::string_view relative,
                                std::filesystem::path& out, bool contentOnly) {
    if (contentOnly && !PortableSourcePath(relative))
        return DocumentError("Nonportable project Content path");
    if (!contentOnly && relative != "Config/DefaultEngine.ini" && relative != "Project.psd1") {
        return DocumentError("Unsupported project configuration path");
    }
    std::error_code ec;
    auto base = std::filesystem::weakly_canonical(HostFilePath(root), ec);
    if (ec)
        return DocumentError("Project root", Core::RuntimeResultCode::IoFailure);
    {
        auto cursor = base;
        for (const auto& part : std::filesystem::u8path(relative)) {
            cursor /= part;
            const auto st = std::filesystem::symlink_status(cursor, ec);
            if (!ec && std::filesystem::is_symlink(st))
                return DocumentError("Source symlink forbidden");
        }
    }
    auto path = std::filesystem::weakly_canonical(base / std::filesystem::u8path(relative), ec);
    if (ec)
        return DocumentError("Source path", Core::RuntimeResultCode::IoFailure);
    auto child = LogicalFilePath(path).lexically_relative(LogicalFilePath(base));
    if (child.empty() || *child.begin() == ".." || child.is_absolute()) {
        return DocumentError("Source path escapes project root");
    }
    out = path;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ReadIdentity(const std::filesystem::path& root, std::string_view relative,
                                 Asset::AssetKind kind, Asset::AssetId& out) {
    Asset::AssetKind pathKind{};
    if (!AssetKindFromPath(relative, pathKind) || pathKind != kind) {
        return DocumentError("Asset extension does not match expected kind: " +
                             std::string(relative));
    }
    std::filesystem::path path;
    auto result = CheckedPath(root, relative, path);
    if (!result)
        return result;

    if (kind == Asset::AssetKind::Mesh) {
        std::vector<std::uint8_t> bytes;
        result = ReadBinaryFile(path, bytes, 128ULL * 1024 * 1024);
        if (!result)
            return result;
        HostAssetFormat::JetMeshData mesh{};
        result = HostAssetFormat::DecodeJetMesh({bytes.data(), bytes.size()}, mesh);
        if (!result)
            return DocumentError("Invalid .jetmesh " + std::string(relative) + ": " +
                                     result.Message(),
                                 result.Code());
        out = mesh.assetId;
        return Core::RuntimeResult::Success();
    }
    if (kind == Asset::AssetKind::Texture) {
        std::vector<std::uint8_t> headerBytes;
        std::uint64_t totalSize = 0;
        result =
            ReadBinaryPrefix(path, HostAssetFormat::kMaxJetTexHeaderBytes, headerBytes, totalSize);
        if (!result)
            return result;
        Asset::AssetId texId{};
        result = HostAssetFormat::DecodeJetTexHeaderIdentity(
            {headerBytes.data(), headerBytes.size()}, totalSize, texId);
        if (!result)
            return DocumentError("Invalid .jettex " + std::string(relative) + ": " +
                                     result.Message(),
                                 result.Code());
        out = texId;
        return Core::RuntimeResult::Success();
    }
    if (kind == Asset::AssetKind::Environment) {
        std::vector<std::uint8_t> bytes;
        result = ReadBinaryFile(path, bytes, HostAssetFormat::kMaxJetEnvPayloadBytes + 4096ULL);
        if (!result)
            return result;
        HostAssetFormat::JetEnvData env{};
        result = HostAssetFormat::DecodeJetEnv({bytes.data(), bytes.size()}, env);
        if (!result)
            return DocumentError("Invalid .jetenv " + std::string(relative) + ": " +
                                     result.Message(),
                                 result.Code());
        out = env.assetId;
        return Core::RuntimeResult::Success();
    }

    std::string source;
    result = ReadText(path, source);
    if (!result)
        return result;
    return ParseEmbeddedAssetId(source, kind, out);
}

Core::RuntimeResult ReadAnyIdentity(const std::filesystem::path& root, std::string_view relative,
                                    Asset::AssetKind& outKind, Asset::AssetId& outId) {
    Asset::AssetKind kind{};
    if (!AssetKindFromPath(relative, kind)) {
        return DocumentError("Unsupported asset extension: " + std::string(relative));
    }
    auto r = ReadIdentity(root, relative, kind, outId);
    if (r)
        outKind = kind;
    return r;
}

Core::RuntimeResult ScanSources(const std::filesystem::path& root, std::vector<SourceEntry>& out,
                                std::vector<std::string>* warnings) {
    std::vector<SourceEntry> next;
    std::set<std::string> paths, ids;
    std::vector<std::string> localWarnings;
    auto content = HostFilePath(root) / "Content";
    if (!std::filesystem::exists(content))
        return DocumentError("Missing Content source root");
    for (auto& entry : std::filesystem::recursive_directory_iterator(content)) {
        if (entry.is_symlink())
            return DocumentError("Source symlink forbidden");
        if (!entry.is_regular_file())
            continue;
        auto path = LogicalFilePath(entry.path())
                        .lexically_relative(LogicalFilePath(HostFilePath(root)))
                        .generic_u8string();
        auto lower = Lower(path);
        if (!paths.insert(lower).second)
            return DocumentError("Source case-folding collision");
        auto ext = entry.path().extension().string();
        if (Lower(ext) == ".meta") {
            return DocumentError("Stray .meta sidecar file is forbidden: " + path);
        }
        if (IsRawAssetExtension(ext)) {
            localWarnings.push_back(
                "Raw asset file in Content/: " + path +
                " — run 'AssetCooker import' to convert it into a self-contained asset.");
            continue;
        }
        Asset::AssetKind kind{};
        if (!AssetKindFromPath(path, kind))
            continue;
        Asset::AssetId id{};
        auto result = ReadIdentity(root, path, kind, id);
        if (!result)
            return result;
        if (!ids.insert(Asset::ToString(id)).second) {
            return DocumentError("Duplicate source AssetId: " + path);
        }
        if (kind == Asset::AssetKind::WorldDocument || kind == Asset::AssetKind::LevelDocument ||
            kind == Asset::AssetKind::ModelDocument) {
            next.push_back(SourceEntry{path, id, kind});
        }
    }
    std::sort(next.begin(), next.end(), [](auto& a, auto& b) { return a.path < b.path; });
    std::sort(localWarnings.begin(), localWarnings.end());
    out = std::move(next);
    if (warnings)
        *warnings = std::move(localWarnings);
    return Core::RuntimeResult::Success();
}

namespace {
struct RootLocations {
    std::size_t schema = std::string_view::npos, key = std::string_view::npos, keyBytes = 0,
                end = std::string_view::npos;
};
Core::RuntimeResult ParseRoots(std::string_view text, std::string_view rootKey,
                               std::string_view extension, std::vector<std::string>& out,
                               std::size_t& begin, std::size_t& length, int* schema = nullptr,
                               RootLocations* locations = nullptr) {
    std::size_t at = 0, depth = 0, start = std::string_view::npos, count = 0;
    std::vector<std::string> roots;
    auto skip = [&]() {
        for (;;) {
            while (at < text.size() &&
                   (text[at] == ' ' || text[at] == '\r' || text[at] == '\n' || text[at] == '\t'))
                ++at;
            if (text.substr(at, 2) == "<#") {
                auto end = text.find("#>", at + 2);
                if (end == std::string_view::npos) {
                    at = text.size();
                    return false;
                }
                at = end + 2;
                continue;
            }
            if (at < text.size() && text[at] == '#') {
                auto end = text.find('\n', at);
                at = end == std::string_view::npos ? text.size() : end + 1;
                continue;
            }
            return true;
        }
    };
    auto quoted = [&](std::string& value, bool literal = false) {
        if (at == text.size() || (text[at] != '\'' && text[at] != '"'))
            return false;
        const char quote = text[at++];
        value.clear();
        while (at < text.size()) {
            char c = text[at++];
            if (c == quote) {
                if (at < text.size() && text[at] == quote) {
                    ++at;
                    value += quote;
                    continue;
                }
                return true;
            }
            if (literal && quote == '"' && c == '$')
                return false;
            if (quote == '"' && c == '`') {
                if (at == text.size())
                    return false;
                c = text[at++];
                if (c == 'n')
                    c = '\n';
                else if (c == 'r')
                    c = '\r';
                else if (c == 't')
                    c = '\t';
            }
            value += c;
        }
        return false;
    };
    while (at < text.size()) {
        if (!skip())
            return DocumentError("Project.psd1 unterminated comment");
        if (at == text.size())
            break;
        char c = text[at];
        if (c == '{') {
            ++depth;
            ++at;
            continue;
        }
        if (c == '}') {
            if (depth == 1 && locations)
                locations->end = at;
            if (depth)
                --depth;
            ++at;
            continue;
        }
        const auto tokenStart = at;
        std::string token;
        if (c == '\'' || c == '"') {
            if (!quoted(token))
                return DocumentError("Project.psd1 literal string");
        } else if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_') {
            auto first = at++;
            while (at < text.size() &&
                   ((text[at] >= 'A' && text[at] <= 'Z') || (text[at] >= 'a' && text[at] <= 'z') ||
                    (text[at] >= '0' && text[at] <= '9') || text[at] == '_'))
                ++at;
            token = std::string(text.substr(first, at - first));
        } else {
            ++at;
            continue;
        }
        const auto tokenEnd = at;
        if (depth == 1 && schema && Lower(token) == "schemaversion") {
            if (!skip() || at == text.size() || text[at++] != '=' || !skip() || *schema != -1)
                return DocumentError("Project.psd1 duplicate/nonliteral SchemaVersion");
            auto first = at;
            while (at < text.size() && text[at] >= '0' && text[at] <= '9')
                ++at;
            if (at - first != 1 || text[first] < '1' || text[first] > '3' ||
                (at < text.size() && text[at] != ';' && text[at] != '}' && text[at] != '#' &&
                 !std::isspace(static_cast<unsigned char>(text[at]))))
                return DocumentError("Project.psd1 SchemaVersion");
            *schema = text[first] - '0';
            if (locations)
                locations->schema = first;
            continue;
        }
        if (depth != 1 || Lower(token) != rootKey)
            continue;
        if (locations) {
            locations->key = tokenStart;
            locations->keyBytes = tokenEnd - tokenStart;
        }
        if (!skip() || at == text.size() || text[at] != '=')
            continue;
        ++at;
        if (!skip())
            return DocumentError("Project.psd1 roots comment");
        if (start != std::string_view::npos || text.substr(at, 2) != "@(")
            return DocumentError("Project.psd1 duplicate/nonliteral roots");
        start = at;
        at += 2;
        for (;;) {
            if (!skip() || at == text.size())
                return DocumentError("Project.psd1 roots array");
            if (text[at] == ')') {
                ++at;
                break;
            }
            if (text[at] == ',') {
                ++at;
                continue;
            }
            std::string path;
            if (!quoted(path, true) || !PortableSourcePath(path) || path.size() < 9 ||
                path.substr(path.size() - 9) != extension || roots.size() == 64) {
                return DocumentError("Project.psd1 literal root paths");
            }
            roots.push_back(std::move(path));
        }
        count = at - start;
    }
    out = std::move(roots);
    begin = start;
    length = count;
    return Core::RuntimeResult::Success();
}
} // namespace

Core::RuntimeResult ParseAdditionalWorldRoots(std::string_view text, std::vector<std::string>& out,
                                              std::size_t& begin, std::size_t& length) {
    return ParseRoots(text, "additionalworldroots", ".jetworld", out, begin, length);
}
Core::RuntimeResult ParseAdditionalLevelRoots(std::string_view text, std::vector<std::string>& out,
                                              std::size_t& begin, std::size_t& length) {
    return ParseRoots(text, "additionallevelroots", ".jetlevel", out, begin, length);
}
Core::RuntimeResult ParseNamedLevelRoots(std::string_view text, std::string_view key,
                                         std::vector<std::string>& out, std::size_t& begin,
                                         std::size_t& length) {
    return ParseRoots(text, Lower(std::string(key)), ".jetlevel", out, begin, length);
}
Core::RuntimeResult ParseProjectRoots(std::string_view text, bool levelRoot,
                                      std::vector<std::string>& out) {
    std::vector<std::string> roots, other;
    std::size_t begin = 0, length = 0, otherBegin = 0, otherLength = 0;
    int schema = -1;
    auto r = ParseRoots(text, levelRoot ? "additionallevelroots" : "additionalworldroots",
                        levelRoot ? ".jetlevel" : ".jetworld", roots, begin, length, &schema);
    if (!r)
        return r;
    r = ParseRoots(text, levelRoot ? "additionalworldroots" : "additionallevelroots",
                   levelRoot ? ".jetworld" : ".jetlevel", other, otherBegin, otherLength);
    if (!r)
        return r;
    if (otherBegin != std::string_view::npos || (levelRoot ? schema != 3 : schema != 2)) {
        return DocumentError(
            "Project schema/root mode conflict; Level roots require schema 3, World roots schema 2");
    }
    out = std::move(roots);
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult ConvertProjectRoots(std::string_view text,
                                        const std::vector<std::string>& levels, std::string& out) {
    std::vector<std::string> old;
    auto r = ParseProjectRoots(text, false, old);
    if (!r)
        return r;
    RootLocations loc;
    std::size_t begin = 0, length = 0;
    int schema = -1;
    r = ParseRoots(text, "additionalworldroots", ".jetworld", old, begin, length, &schema, &loc);
    if (!r)
        return r;
    if (schema != 2 || loc.schema == std::string_view::npos || loc.end == std::string_view::npos) {
        return DocumentError("Migration project schema locations");
    }
    std::string literal = "@(";
    for (std::size_t i = 0; i < levels.size(); ++i) {
        if (!PortableSourcePath(levels[i]))
            return DocumentError("Migration Level root path");
        if (i)
            literal += ", ";
        literal += '\'';
        for (char c : levels[i]) {
            literal += c;
            if (c == '\'')
                literal += '\'';
        }
        literal += '\'';
    }
    literal += ')';
    struct Edit {
        std::size_t at, count;
        std::string bytes;
    };
    std::vector<Edit> edits{{loc.schema, 1, "3"}};
    if (begin != std::string_view::npos) {
        edits.push_back({begin, length, literal});
        edits.push_back({loc.key, loc.keyBytes, "AdditionalLevelRoots"});
    } else {
        edits.push_back({loc.end, 0, "\nAdditionalLevelRoots=" + literal + "\n"});
    }
    std::sort(edits.begin(), edits.end(), [](const auto& a, const auto& b) { return a.at > b.at; });
    std::string next(text);
    for (const auto& e : edits)
        next.replace(e.at, e.count, e.bytes);
    std::vector<std::string> checked;
    r = ParseProjectRoots(next, true, checked);
    if (r)
        out = std::move(next);
    return r;
}
} // namespace JetEngine::SceneFramework::Host
