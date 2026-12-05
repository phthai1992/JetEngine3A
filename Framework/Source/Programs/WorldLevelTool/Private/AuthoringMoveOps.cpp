#include "AuthoringMoveOps.h"
#include "CookedPayload.h"
#include "HostFilePath.h"
#include "JetMeshCodec.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <fstream>
#include <functional>
#include <map>
#include <random>
#include <sstream>
#include <vector>

namespace JetEngine::SceneFramework::Host {
namespace fs = std::filesystem;

namespace Detail {

Asset::AssetKind DocKind(std::string_view path) {
    return path.size() >= 9 && path.substr(path.size() - 9) == ".jetworld"
               ? Asset::AssetKind::WorldDocument
               : (path.size() >= 9 && path.substr(path.size() - 9) == ".jetmodel"
                      ? Asset::AssetKind::ModelDocument
                      : Asset::AssetKind::LevelDocument);
}

bool IsDocumentExtension(std::string_view p) {
    return p.size() >= 9 &&
           (p.substr(p.size() - 9) == ".jetworld" || p.substr(p.size() - 9) == ".jetlevel" ||
            p.substr(p.size() - 9) == ".jetmodel");
}

Asset::AssetId NewId() {
    std::random_device random;
    Asset::AssetId id;
    for (auto& b : id.bytes)
        b = static_cast<std::uint8_t>(random());
    id.bytes[6] = (id.bytes[6] & 15) | 64;
    id.bytes[8] = (id.bytes[8] & 63) | 128;
    return id;
}

std::string FoldLower(std::string_view s) {
    std::string o(s);
    for (char& c : o)
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    return o;
}

bool HasFoldedSourceCollision(const fs::path& root, std::string_view relative) {
    std::error_code ec;
    const auto content = HostFilePath(root) / "Content";
    if (!fs::exists(content, ec))
        return false;
    const auto folded = FoldLower(relative);
    for (const auto& entry : fs::recursive_directory_iterator(content, ec)) {
        if (ec)
            break;
        if (!entry.is_regular_file(ec) && !entry.is_symlink(ec))
            continue;
        const auto rel = FoldLower(LogicalFilePath(entry.path())
                                       .lexically_relative(LogicalFilePath(HostFilePath(root)))
                                       .generic_u8string());
        if (rel == folded)
            return true;
    }
    return false;
}

std::string Format(const toml::table& table) {
    std::ostringstream out;
    out << toml::toml_formatter{table} << '\n';
    return out.str();
}

ResolveSource MakeProjectResolver(const fs::path& root) {
    return [&root](std::string_view p, Asset::AssetId& asset) -> Core::RuntimeResult {
        Asset::AssetKind resolvedKind{};
        return ReadAnyIdentity(root, p, resolvedKind, asset);
    };
}

Core::RuntimeResult WriteDocument(const fs::path& root, std::string_view relative,
                                  std::string_view source) {
    if (!IsDocumentExtension(relative))
        return DocumentError("Document extension");
    fs::path path;
    auto r = CheckedPath(root, relative, path);
    if (!r)
        return r;
    if (fs::exists(path) || HasFoldedSourceCollision(root, relative)) {
        return DocumentError("Destination exists; refusing overwrite");
    }
    const auto kind = DocKind(relative);
    SourceDocument parsed;
    r = ParseSource(source, kind, MakeProjectResolver(root), parsed);
    if (!r)
        return r;
    return WriteChanged(path, parsed.canonical, true);
}

} // namespace Detail

namespace {

struct MoveEdit {
    fs::path path;
    std::string before;
    std::string after;
};

bool ReplaceStringArray(toml::array* arr, std::string_view oldVal, std::string_view newVal) {
    if (!arr)
        return false;
    bool changed = false;
    for (auto& item : *arr) {
        if (item.value<std::string>() == oldVal) {
            *item.as_string() = std::string(newVal);
            changed = true;
        }
    }
    return changed;
}

bool ReplaceStringTableValues(toml::table* tbl, std::string_view oldVal, std::string_view newVal) {
    if (!tbl)
        return false;
    bool changed = false;
    for (auto& [_, node] : *tbl) {
        if (node.value<std::string>() == oldVal) {
            *node.as_string() = std::string(newVal);
            changed = true;
        }
    }
    return changed;
}

bool ReplaceStringField(toml::table& tbl, std::string_view key, std::string_view oldVal,
                        std::string_view newVal) {
    if (tbl[key].value<std::string>() == oldVal) {
        tbl.insert_or_assign(key, std::string(newVal));
        return true;
    }
    return false;
}

bool RewriteDocumentTableReferences(toml::table& table, Asset::AssetKind fileKind,
                                    std::string_view source, std::string_view destination) {
    bool changed = false;
    if (fileKind == Asset::AssetKind::WorldDocument) {
        changed |= ReplaceStringField(table, "persistentLevel", source, destination);
        if (auto* levels = table["levels"].as_array()) {
            for (auto& slot : *levels) {
                if (auto* t = slot.as_table())
                    changed |= ReplaceStringField(*t, "asset", source, destination);
            }
        }
    } else if (fileKind == Asset::AssetKind::LevelDocument) {
        changed |=
            ReplaceStringArray(table["initialStreamingLevels"].as_array(), source, destination);
        changed |= ReplaceStringArray(table["dependencies"].as_array(), source, destination);
        changed |= ReplaceStringArray(table["preparedModels"].as_array(), source, destination);
        changed |= ReplaceStringArray(table["runtimeMaterials"].as_array(), source, destination);
        if (auto* objs = table["objects"].as_array()) {
            for (auto& obj : *objs) {
                auto* ot = obj.as_table();
                if (!ot)
                    continue;
                if (auto* visual = (*ot)["visual"].as_table()) {
                    changed |= ReplaceStringField(*visual, "mesh", source, destination);
                    changed |= ReplaceStringField(*visual, "material", source, destination);
                }
                if (auto* comps = (*ot)["components"].as_array()) {
                    for (auto& comp : *comps) {
                        auto* ct = comp.as_table();
                        if (!ct)
                            continue;
                        const auto compType = (*ct)["type"].value<std::string>().value_or("");
                        if (auto* data = (*ct)["data"].as_table()) {
                            if (compType == "jet.mesh") {
                                changed |= ReplaceStringField(*data, "mesh", source, destination);
                                changed |=
                                    ReplaceStringField(*data, "material", source, destination);
                                changed |= ReplaceStringTableValues(
                                    (*data)["materials"].as_table(), source, destination);
                            } else if (compType == "jet.skyLight") {
                                changed |=
                                    ReplaceStringField(*data, "environment", source, destination);
                            }
                        }
                    }
                }
                if (auto* m = (*ot)["model"].as_table()) {
                    changed |= ReplaceStringField(*m, "asset", source, destination);
                    if (auto* ovs = (*m)["nodeOverrides"].as_array()) {
                        for (auto& ov : *ovs) {
                            if (auto* ovt = ov.as_table()) {
                                changed |= ReplaceStringTableValues((*ovt)["materials"].as_table(),
                                                                    source, destination);
                            }
                        }
                    }
                }
            }
        }
    } else if (fileKind == Asset::AssetKind::ModelDocument) {
        if (auto* nodes = table["nodes"].as_array()) {
            for (auto& node : *nodes) {
                auto* nt = node.as_table();
                if (!nt)
                    continue;
                changed |= ReplaceStringField(*nt, "mesh", source, destination);
                changed |= ReplaceStringField(*nt, "material", source, destination);
                changed |=
                    ReplaceStringTableValues((*nt)["materials"].as_table(), source, destination);
            }
        }
    }
    return changed;
}

Core::RuntimeResult CollectMoveContentEdits(const fs::path& root, std::string_view source,
                                            std::string_view destination, Asset::AssetKind srcKind,
                                            std::vector<MoveEdit>& edits) {
    const auto contentDir = HostFilePath(root) / "Content";
    std::error_code iterEc;
    for (const auto& entry : fs::recursive_directory_iterator(contentDir, iterEc)) {
        if (iterEc)
            return DocumentError("Move scan Content directory", Core::RuntimeResultCode::IoFailure);
        if (!entry.is_regular_file(iterEc) || iterEc)
            continue;
        const auto rel = LogicalFilePath(entry.path())
                             .lexically_relative(LogicalFilePath(HostFilePath(root)))
                             .generic_u8string();
        Asset::AssetKind fileKind{};
        if (!AssetKindFromPath(rel, fileKind))
            continue;

        if (fileKind == Asset::AssetKind::WorldDocument ||
            fileKind == Asset::AssetKind::LevelDocument ||
            fileKind == Asset::AssetKind::ModelDocument) {
            SourceDocument validDoc;
            auto r = ReadSource(root, rel, validDoc);
            if (!r)
                return r;
            std::string text;
            r = ReadText(entry.path(), text);
            if (!r)
                return r;
            auto parsedToml = toml::parse(text);
            if (!parsedToml)
                return DocumentError("Move referencer TOML");
            auto& table = parsedToml.table();
            if (RewriteDocumentTableReferences(table, fileKind, source, destination)) {
                edits.push_back({root / fs::u8path(rel), text, Detail::Format(table)});
            }
        } else if (fileKind == Asset::AssetKind::Material && srcKind == Asset::AssetKind::Texture) {
            std::string text;
            auto r = ReadText(entry.path(), text);
            if (!r)
                return r;
            auto parsedToml = toml::parse(text);
            if (!parsedToml)
                return DocumentError("Move material TOML");
            auto& table = parsedToml.table();
            bool changed = false;
            if (auto* texTbl = table["textures"].as_table()) {
                for (const char* k : {"baseColorMap", "metallicRoughnessMap", "normalMap",
                                      "occlusionMap", "emissiveMap"}) {
                    changed |= ReplaceStringField(*texTbl, k, source, destination);
                }
            }
            if (changed) {
                edits.push_back({root / fs::u8path(rel), text, Detail::Format(table)});
            }
        } else if (fileKind == Asset::AssetKind::Mesh && srcKind == Asset::AssetKind::Material) {
            std::error_code fsec;
            const auto sz = fs::file_size(HostFilePath(entry.path()), fsec);
            if (fsec)
                return DocumentError("Move .jetmesh size", Core::RuntimeResultCode::IoFailure);
            if (sz > 128ULL * 1024 * 1024)
                return DocumentError("Move .jetmesh size cap",
                                     Core::RuntimeResultCode::CapacityExceeded);
            std::ifstream in(HostFilePath(entry.path()), std::ios::binary);
            if (!in)
                return DocumentError("Move .jetmesh open", Core::RuntimeResultCode::IoFailure);
            std::string beforeBytes(static_cast<std::size_t>(sz), '\0');
            if (sz && !in.read(beforeBytes.data(), static_cast<std::streamsize>(sz))) {
                return DocumentError("Move .jetmesh read", Core::RuntimeResultCode::IoFailure);
            }
            std::vector<std::uint8_t> rewritten;
            std::uint32_t rewrittenCount = 0;
            auto r = HostAssetFormat::RewriteMeshMaterialSlotPath(
                {reinterpret_cast<const std::uint8_t*>(beforeBytes.data()), beforeBytes.size()},
                source, destination, rewritten, rewrittenCount);
            if (!r)
                return DocumentError("Move .jetmesh rewrite " + rel + ": " + r.Message(),
                                     r.Code());
            if (rewrittenCount > 0) {
                std::string afterBytes(reinterpret_cast<const char*>(rewritten.data()),
                                       rewritten.size());
                edits.push_back(
                    {root / fs::u8path(rel), std::move(beforeBytes), std::move(afterBytes)});
            }
        }
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult CollectMoveConfigEdits(const fs::path& root, std::string_view source,
                                           std::string_view destination, Asset::AssetKind srcKind,
                                           std::vector<MoveEdit>& edits) {
    const bool isRootDoc =
        (srcKind == Asset::AssetKind::LevelDocument || srcKind == Asset::AssetKind::WorldDocument);
    if (!isRootDoc)
        return Core::RuntimeResult::Success();

    auto ini = root / "Config/DefaultEngine.ini";
    if (fs::exists(ini)) {
        std::string text;
        auto r = ReadText(ini, text);
        if (!r)
            return r;
        StartupConfig c;
        r = ParseStartupConfig(text, c);
        if (!r)
            return r;
        bool changed = false;
        auto& game = c.levelRoot ? c.gameDefaultLevel : c.gameDefaultWorld;
        auto& editor = c.levelRoot ? c.editorStartupLevel : c.editorStartupWorld;
        if (game == source) {
            game = destination;
            changed = true;
        }
        if (editor == source) {
            editor = destination;
            changed = true;
        }
        if (changed) {
            edits.push_back(
                {ini, text,
                 std::string(c.levelRoot ? "[Levels]\nGameDefaultLevel="
                                         : "[Worlds]\nGameDefaultWorld=") +
                     game + "\n" +
                     (editor.empty() ? ""
                                     : std::string(c.levelRoot ? "EditorStartupLevel="
                                                               : "EditorStartupWorld=") +
                                           editor + "\n")});
        }
    }
    auto metadata = root / "Project.psd1";
    if (fs::exists(metadata)) {
        std::string before;
        auto r = ReadText(metadata, before);
        if (!r)
            return r;
        std::string after = before;
        bool anyChanged = false;
        auto updateRootsArray = [&](std::string_view keyName) -> Core::RuntimeResult {
            std::vector<std::string> roots;
            std::size_t begin = 0, length = 0;
            auto pr = srcKind == Asset::AssetKind::LevelDocument
                          ? ParseNamedLevelRoots(after, keyName, roots, begin, length)
                          : ParseAdditionalWorldRoots(after, roots, begin, length);
            if (!pr)
                return pr;
            if (begin == std::string_view::npos)
                return Core::RuntimeResult::Success();
            bool changed = false;
            for (auto& path : roots)
                if (path == source) {
                    path = destination;
                    changed = true;
                }
            if (changed) {
                std::string literal = "@(";
                for (std::size_t i = 0; i < roots.size(); ++i) {
                    if (i)
                        literal += ", ";
                    literal += '\'';
                    for (char c : roots[i]) {
                        literal += c;
                        if (c == '\'')
                            literal += '\'';
                    }
                    literal += '\'';
                }
                literal += ')';
                after.replace(begin, length, literal);
                anyChanged = true;
            }
            return Core::RuntimeResult::Success();
        };
        if (srcKind == Asset::AssetKind::LevelDocument) {
            for (auto k :
                 {"AdditionalLevelRoots", "OptInSectionedLevelRoots", "OptInModelLevelRoots"}) {
                r = updateRootsArray(k);
                if (!r)
                    return r;
            }
        } else {
            r = updateRootsArray("AdditionalWorldRoots");
            if (!r)
                return r;
        }
        if (anyChanged)
            edits.push_back({metadata, before, after});
    }
    return Core::RuntimeResult::Success();
}

} // namespace

Core::RuntimeResult ReadSource(const fs::path& root, std::string_view relative,
                               SourceDocument& out) {
    if (!Detail::IsDocumentExtension(relative))
        return DocumentError("Document extension");
    fs::path path;
    auto r = CheckedPath(root, relative, path);
    if (!r)
        return r;
    const auto kind = Detail::DocKind(relative);
    std::string text;
    r = ReadText(path, text);
    if (!r)
        return r;
    SourceDocument next;
    r = ParseSource(text, kind, Detail::MakeProjectResolver(root), next);
    if (!r)
        return r;
    if (next.kind == Asset::AssetKind::LevelDocument) {
        WorldValue value;
        r = DecodeWorldValue({next.body.data(), next.body.size()}, value);
        if (!r)
            return r;
        LevelDocument level;
        r = DecodeLevelDocument(value, level);
        if (!r)
            return r;
        for (unsigned i = 0; i < level.initialStreamingCount; ++i) {
            if (level.initialStreamingLevels[i] == next.assetId)
                return DocumentError("Level self reference");
        }
    }
    out = std::move(next);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult NewLevel(const fs::path& root, std::string_view path, std::string_view name,
                             std::uint32_t schema) {
    if ((schema != 2 && schema != 3 && schema != 4 && schema != 5) || path.size() < 9 ||
        path.substr(path.size() - 9) != ".jetlevel" || name.empty() || name.size() > 128 ||
        !ValidUtf8(name)) {
        return DocumentError("New Level path/name");
    }
    toml::table table{{"format", "jetlevel"},
                      {"version", schema},
                      {"assetId", Asset::ToString(Detail::NewId())},
                      {"name", std::string(name)},
                      {"dependencies", toml::array{}},
                      {"objects", toml::array{}}};
    return Detail::WriteDocument(root, path, Detail::Format(table));
}

Core::RuntimeResult NewModel(const fs::path& root, std::string_view path, std::string_view name) {
    if (path.size() < 9 || path.substr(path.size() - 9) != ".jetmodel" || name.empty() ||
        name.size() > 128 || !ValidUtf8(name)) {
        return DocumentError("New Model path/name");
    }
    toml::table pivot{{"key", "pivot"},
                      {"kind", "scene"},
                      {"parent", "@root"},
                      {"transform", toml::table{{"translation", toml::array{0.0, 0.0, 0.0}},
                                                {"rotation", toml::array{0.0, 0.0, 0.0, 1.0}},
                                                {"scale", toml::array{1.0, 1.0, 1.0}}}}};
    toml::table table{{"format", "jetmodel"},
                      {"version", 1},
                      {"assetId", Asset::ToString(Detail::NewId())},
                      {"name", std::string(name)},
                      {"nodes", toml::array{std::move(pivot)}}};
    return Detail::WriteDocument(root, path, Detail::Format(table));
}

Core::RuntimeResult Canonicalize(const fs::path& root, std::string_view path) {
    SourceDocument source;
    auto r = ReadSource(root, path, source);
    if (!r)
        return r;
    fs::path destination;
    r = CheckedPath(root, path, destination);
    if (!r)
        return r;
    return WriteChanged(destination, source.canonical);
}

Core::RuntimeResult Duplicate(const fs::path& root, std::string_view source,
                              std::string_view destination) {
    if (!Detail::IsDocumentExtension(source) || !Detail::IsDocumentExtension(destination) ||
        Detail::DocKind(source) != Detail::DocKind(destination)) {
        return DocumentError("Duplicate document kind");
    }
    SourceDocument parsed;
    auto r = ReadSource(root, source, parsed);
    if (!r)
        return r;
    auto toml = toml::parse(parsed.canonical);
    if (!toml)
        return DocumentError("Duplicate TOML parse");
    toml.table().insert_or_assign("assetId", Asset::ToString(Detail::NewId()));
    return Detail::WriteDocument(root, destination, Detail::Format(toml.table()));
}

Core::RuntimeResult ValidateProject(const fs::path& root, std::vector<SourceEntry>* entries,
                                    StartupConfig* config, std::vector<std::string>* warnings) {
    std::vector<SourceEntry> sources;
    auto r = ScanSources(root, sources, warnings);
    if (!r)
        return r;
    std::map<std::string, std::vector<Asset::AssetId>> edges;
    for (const auto& entry : sources) {
        SourceDocument parsed;
        r = ReadSource(root, entry.path, parsed);
        if (!r)
            return DocumentError(entry.path + ": " + r.Message(), r.Code());
        if (entry.kind == Asset::AssetKind::LevelDocument) {
            WorldValue value;
            r = DecodeWorldValue({parsed.body.data(), parsed.body.size()}, value);
            if (!r)
                return r;
            LevelDocument doc;
            r = DecodeLevelDocument(value, doc);
            if (!r)
                return r;
            edges[Asset::ToString(entry.id)] = {doc.initialStreamingLevels.begin(),
                                                doc.initialStreamingLevels.begin() +
                                                    doc.initialStreamingCount};
        }
    }
    std::map<std::string, unsigned> visited;
    std::function<bool(const std::string&)> visit = [&](const std::string& id) {
        auto& state = visited[id];
        if (state == 1)
            return false;
        if (state == 2)
            return true;
        state = 1;
        for (auto dep : edges[id])
            if (!visit(Asset::ToString(dep)))
                return false;
        state = 2;
        return true;
    };
    for (const auto& edge : edges)
        if (!visit(edge.first))
            return DocumentError("Level opening dependency cycle");

    fs::path ini;
    r = CheckedPath(root, "Config/DefaultEngine.ini", ini, false);
    if (!r)
        return r;
    std::string text;
    r = ReadText(ini, text);
    if (!r)
        return r;
    StartupConfig startup;
    r = ParseStartupConfig(text, startup);
    if (!r)
        return r;
    Asset::AssetId id;
    r = ReadIdentity(root, startup.GamePath(), startup.RootKind(), id);
    if (!r)
        return DocumentError("Game default " + startup.GamePath() + ": " + r.Message(), r.Code());
    if (!startup.EditorPath().empty()) {
        r = ReadIdentity(root, startup.EditorPath(), startup.RootKind(), id);
        if (!r)
            return r;
    }
    if (fs::exists(root / "Project.psd1")) {
        r = ReadText(root / "Project.psd1", text);
        if (!r)
            return r;
        std::vector<std::string> roots;
        r = ParseProjectRoots(text, startup.levelRoot, roots);
        if (!r)
            return r;
        for (const auto& path : roots) {
            r = ReadIdentity(root, path, startup.RootKind(), id);
            if (!r)
                return r;
        }
    }
    if (entries)
        *entries = std::move(sources);
    if (config)
        *config = std::move(startup);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult Move(const fs::path& root, std::string_view source,
                         std::string_view destination) {
    Asset::AssetKind srcKind{}, dstKind{};
    if (!AssetKindFromPath(source, srcKind) || !AssetKindFromPath(destination, dstKind) ||
        srcKind != dstKind) {
        return DocumentError("Move asset kind mismatch or unsupported extension");
    }
    if (Detail::FoldLower(source) == Detail::FoldLower(destination))
        return DocumentError("Move destination case conflict");
    fs::path from, to;
    auto r = CheckedPath(root, source, from);
    if (!r)
        return r;
    r = CheckedPath(root, destination, to);
    if (!r)
        return r;
    if (fs::exists(to) || Detail::HasFoldedSourceCollision(root, destination)) {
        return DocumentError("Move destination exists");
    }
    Asset::AssetId id;
    r = ReadIdentity(root, source, srcKind, id);
    if (!r)
        return r;
    if (srcKind == Asset::AssetKind::WorldDocument || srcKind == Asset::AssetKind::LevelDocument ||
        srcKind == Asset::AssetKind::ModelDocument) {
        SourceDocument parsed;
        r = ReadSource(root, source, parsed);
        if (!r)
            return r;
    }

    std::vector<SourceEntry> entries;
    r = ScanSources(root, entries);
    if (!r)
        return r;

    std::vector<MoveEdit> edits;
    r = CollectMoveContentEdits(root, source, destination, srcKind, edits);
    if (!r)
        return r;
    r = CollectMoveConfigEdits(root, source, destination, srcKind, edits);
    if (!r)
        return r;

    std::error_code ec;
    fs::create_directories(HostFilePath(to.parent_path()), ec);
    if (ec)
        return DocumentError("Move destination directory", Core::RuntimeResultCode::IoFailure);
    fs::rename(HostFilePath(from), HostFilePath(to), ec);
    if (ec)
        return DocumentError("Move source", Core::RuntimeResultCode::IoFailure);

    std::size_t done = 0;
    for (; done < edits.size(); ++done) {
        r = WriteChanged(edits[done].path, edits[done].after);
        if (!r)
            break;
    }
    if (!r) {
        while (done) {
            --done;
            (void)WriteChanged(edits[done].path, edits[done].before);
        }
        fs::rename(HostFilePath(to), HostFilePath(from), ec);
        return r;
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult CreateStarter(const fs::path& root, std::string_view meshPath,
                                  std::string_view materialPath, std::uint32_t schema) {
    if ((schema != 2 && schema != 3 && schema != 4 && schema != 5) ||
        !PortableSourcePath(meshPath) || !PortableSourcePath(materialPath)) {
        return DocumentError("Starter project mesh/material paths");
    }
    Asset::AssetId meshId{}, matId{};
    if (auto r = ReadIdentity(root, meshPath, Asset::AssetKind::Mesh, meshId); !r)
        return r;
    if (auto r = ReadIdentity(root, materialPath, Asset::AssetKind::Material, matId); !r)
        return r;
    if (meshId == matId)
        return DocumentError("Starter project mesh/material IDs collide");

    if (fs::exists(root / "Project.psd1")) {
        std::string metadata;
        auto r = ReadText(root / "Project.psd1", metadata);
        if (!r)
            return r;
        std::vector<std::string> roots;
        r = ParseProjectRoots(metadata, true, roots);
        if (!r)
            return r;
    }
    for (auto path : {"Config/DefaultEngine.ini", "Content/Levels/Main.jetlevel"}) {
        if (fs::exists(root / path))
            return DocumentError("Starter destination exists; refusing overwrite");
    }
    auto levelId = Detail::NewId(), camera = Detail::NewId(), object = Detail::NewId();
    auto objectText = [](Asset::AssetId id, const char* name, const char* translation) {
        return "[[objects]]\nid='" + Asset::ToString(id) +
               "'\ntype='jet.scene.object'\ndataVersion=1\nname='" + name +
               "'\nupdateEnabled=false\nvisible=true\n[objects.transform]\ntranslation=" +
               translation + "\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.data]\n";
    };
    const std::string mPath(meshPath), matPath(materialPath);
    auto main = std::string("format='jetlevel'\nversion=2\nassetId='") + Asset::ToString(levelId) +
                "'\nname='Main'\ndependencies=[]\n" + objectText(camera, "MainCamera", "[0,0,0]") +
                objectText(object, "Starter", "[0,0,3]") + "[objects.visual]\nmesh='" + mPath +
                "'\nmaterial='" + matPath + "'\n" + "[viewpoint]\nobject='" +
                Asset::ToString(camera) +
                "'\nverticalFovRadians=1.0\nnearPlane=0.1\nfarPlane=1000.0\n";
    if (schema >= 3) {
        main = "format='jetlevel'\nversion=" + std::to_string(schema) + "\nassetId='" +
               Asset::ToString(levelId) + "'\nname='Main'\ndependencies=['" + mPath + "','" +
               matPath + "']\n";
        main +=
            objectText(camera, "MainCamera", "[0,0,0]") +
            "[[objects.components]]\nkey='camera'\ntype='jet.camera'\ndataVersion=1\n[objects.components.data]\nverticalFovRadians=1.0\nnearPlane=0.1\nfarPlane=1000.0\n";
        if (schema == 3) {
            main +=
                objectText(object, "Starter", "[0,0,3]") +
                "[[objects.components]]\nkey='body'\ntype='jet.mesh'\ndataVersion=1\n[objects.components.data]\nmesh='" +
                mPath + "'\nmaterial='" + matPath + "'\n[viewpoint]\nobject='" +
                Asset::ToString(camera) + "'\ncomponent='camera'\n";
        } else {
            main +=
                objectText(object, "Starter", "[0,0,3]") +
                "[[objects.components]]\nkey='body'\ntype='jet.mesh'\ndataVersion=2\n[objects.components.data]\nmesh='" +
                mPath + "'\nvisible=true\n[viewpoint]\nobject='" + Asset::ToString(camera) +
                "'\ncomponent='camera'\n";
        }
    }
    auto r = Detail::WriteDocument(root, "Content/Levels/Main.jetlevel", main);
    if (!r)
        return r;
    return WriteChanged(
        root / "Config/DefaultEngine.ini",
        "[Levels]\nGameDefaultLevel=Content/Levels/Main.jetlevel\nEditorStartupLevel=Content/Levels/Main.jetlevel\n",
        true);
}

} // namespace JetEngine::SceneFramework::Host
