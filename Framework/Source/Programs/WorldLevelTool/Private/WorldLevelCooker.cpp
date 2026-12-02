#include "WorldLevelCooker.h"
#include "HostFilePath.h"
#include "HostJson.h"
#include "MeshSections.h"
#include "ModelDocument.h"
#include "ProjectContent.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
namespace JetEngine::SceneFramework::Host {
namespace {
using Bytes = std::vector<std::uint8_t>;
namespace fs = std::filesystem;
// Host-only bounded JSON manifest reader. It never enters Runtime or public
// gameplay headers, and does not execute project/build metadata.
using JsonDetail::Json;
using JsonDetail::JsonReader;
using JsonDetail::Q;
void U32(Bytes& out, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
void U64(Bytes& out, std::uint64_t v) {
    for (unsigned i = 0; i < 8; ++i)
        out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
template <class T> void Raw(Bytes& out, const T& v) {
    out.insert(out.end(), v.begin(), v.end());
}
void Component(Bytes& out, std::string_view s) {
    U64(out, s.size());
    out.insert(out.end(), s.begin(), s.end());
}
struct Record {
    Asset::CookedPayloadDesc desc{};
    std::string path;
    Bytes bytes;
    std::vector<Asset::AssetId> dependencies;
    bool selected = false;
};
std::string RecordJson(const Record& r) {
    std::string s = "{\"Id\":" + Q(Asset::ToString(r.desc.id)) +
                    ",\"Kind\":" + std::to_string(static_cast<unsigned>(r.desc.kind)) +
                    ",\"Key\":" + Q(Asset::ToString(r.desc.key)) +
                    ",\"Digest\":" + Q(Asset::ToString(r.desc.digest)) + ",\"Path\":" + Q(r.path) +
                    ",\"ByteSize\":" + std::to_string(r.desc.byteSize) + ",\"Dependencies\":[";
    for (std::size_t i = 0; i < r.dependencies.size(); ++i) {
        if (i)
            s += ',';
        s += Q(Asset::ToString(r.dependencies[i]));
    }
    return s + "]}";
}
std::string JsonText(const Json& v) {
    if (v.type == Json::Text)
        return Q(v.text);
    if (v.type == Json::Number || v.type == Json::Boolean || v.type == Json::Null)
        return v.text;
    std::string s = v.type == Json::Array ? "[" : "{";
    bool first = true;
    if (v.type == Json::Array)
        for (auto& child : v.array) {
            if (!first)
                s += ',';
            first = false;
            s += JsonText(child);
        }
    else
        for (auto& pair : v.table) {
            if (!first)
                s += ',';
            first = false;
            s += Q(pair.first) + ":" + JsonText(pair.second);
        }
    return s + (v.type == Json::Array ? "]" : "}");
}
struct CookResultError : std::runtime_error {
    Core::RuntimeResultCode code;
    CookResultError(std::string msg, Core::RuntimeResultCode c)
        : std::runtime_error(std::move(msg)), code(c) {
    }
};
void Check(Core::RuntimeResult r) {
    if (!r)
        throw CookResultError(r.Stage() + ": " + r.Message(), r.Code());
}
[[noreturn]] void FailCode(std::string msg, Core::RuntimeResultCode c) {
    throw CookResultError(std::move(msg), c);
}
Bytes ReadBytes(const fs::path& path, std::uint64_t maximum = 64 * 1024 * 1024) {
    auto size = fs::file_size(HostFilePath(path));
    if (size > maximum)
        throw std::runtime_error("cook input size cap");
    std::ifstream in(HostFilePath(path), std::ios::binary);
    Bytes out(static_cast<std::size_t>(size));
    if (size && !in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(size)))
        throw std::runtime_error("cook input read");
    return out;
}
void WriteBytes(const fs::path& path, const Bytes& bytes) {
    Check(WriteChanged(path, {reinterpret_cast<const char*>(bytes.data()), bytes.size()}));
}
Record Envelope(Asset::AssetId id, Asset::AssetKind kind, const Bytes& body,
                std::vector<Asset::AssetId> deps, const std::map<std::string, Record>& records,
                std::string_view platform, std::uint32_t semanticVersion = 1) {
    std::sort(deps.begin(), deps.end(), [](auto a, auto b) { return a.bytes < b.bytes; });
    Bytes edges;
    for (auto dep : deps) {
        auto i = records.find(Asset::ToString(dep));
        if (i == records.end())
            throw std::runtime_error("missing direct dependency " + Asset::ToString(dep));
        Raw(edges, dep.bytes);
        Raw(edges, i->second.desc.key.bytes);
    }
    Bytes canonical;
    Component(canonical, "JetWorldLevelCook/1");
    U32(canonical, static_cast<std::uint32_t>(kind));
    U32(canonical, semanticVersion);
    Component(canonical, std::string("LevelStreaming-") + std::string(platform));
    U64(canonical, body.size());
    Raw(canonical, body);
    U32(canonical, static_cast<std::uint32_t>(deps.size()));
    U64(canonical, edges.size());
    Raw(canonical, edges);
    Record out;
    out.desc.id = id;
    out.desc.kind = kind;
    out.desc.key = Asset::ComputeSha256({canonical.data(), canonical.size()});
    out.dependencies = std::move(deps);
    out.path = "Definitions/" + Asset::ToString(id) + ".jec";
    auto& b = out.bytes;
    Raw(b, std::string("JETCOOK2"));
    U32(b, 2);
    U32(b, 96);
    Raw(b, id.bytes);
    Raw(b, out.desc.key.bytes);
    U64(b, 160 + body.size() + edges.size());
    U64(b, 96);
    U32(b, 2);
    U32(b, static_cast<std::uint32_t>(kind));
    U64(b, 0);
    U32(b, 0x4c415644);
    U32(b, 1);
    U64(b, 160);
    U64(b, body.size());
    U32(b, 0);
    U32(b, 1);
    U32(b, 0x53504544);
    U32(b, static_cast<std::uint32_t>(out.dependencies.size()));
    U64(b, 160 + body.size());
    U64(b, edges.size());
    U32(b, 48);
    U32(b, 0);
    Raw(b, body);
    Raw(b, edges);
    out.desc.byteSize = b.size();
    out.desc.digest = Asset::ComputeSha256({b.data(), b.size()});
    Asset::CookedPayloadView view;
    Check(Asset::ValidateCookedPayload({b.data(), b.size()}, out.desc, {}, view));
    return out;
}
std::vector<std::string> AdditionalRoots(const fs::path& root, bool levelRoot,
                                         bool includeOptInModels) {
    std::vector<std::string> roots;
    if (!fs::exists(root / "Project.psd1"))
        return roots;
    std::string text;
    Check(ReadText(root / "Project.psd1", text));
    Check(ParseProjectRoots(text, levelRoot, roots));
    if (includeOptInModels && levelRoot) {
        for (const char* optKey : {"OptInSectionedLevelRoots", "OptInModelLevelRoots"}) {
            std::vector<std::string> extra;
            std::size_t begin = 0, length = 0;
            Check(ParseNamedLevelRoots(text, optKey, extra, begin, length));
            for (const auto& p : extra)
                if (std::find(roots.begin(), roots.end(), p) == roots.end())
                    roots.push_back(p);
        }
    }
    return roots;
}
}
Core::RuntimeResult CookProject(const fs::path& projectRoot, std::string_view platform,
                                const fs::path& sourceManifest, const fs::path& targetOutput,
                                bool includeOptInModels) {
    try {
        const auto root = LogicalFilePath(projectRoot),
                   technicalManifest = LogicalFilePath(sourceManifest),
                   output = LogicalFilePath(targetOutput);
        auto absolute = fs::weakly_canonical(output);
        bool generated = false, descendant = false;
        for (const auto& part : absolute) {
            if (generated)
                descendant = true;
            if (part == "Intermediate" || part == "DerivedData" || part == "Saved") {
                generated = true;
                descendant = false;
            }
        }
        if (!generated || !descendant || absolute.filename().empty())
            return DocumentError("Cook output requires an ignored descendant directory",
                                 Core::RuntimeResultCode::InvalidArgument);
        if (platform != "Windows" && platform != "Android")
            return DocumentError("Cook platform", Core::RuntimeResultCode::InvalidArgument);
        std::vector<SourceEntry> entries;
        StartupConfig startup;
        Check(ValidateProject(root, &entries, &startup));
        std::map<std::string, SourceEntry> sourceById;
        for (auto& entry : entries)
            sourceById.emplace(Asset::ToString(entry.id), entry);
        auto bytes = ReadBytes(technicalManifest, 64 * 1024 * 1024);
        std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        if (text.substr(0, 3) == "\xef\xbb\xbf")
            text.remove_prefix(3);
        JsonReader reader{text};
        auto manifest = reader.Read();
        reader.Space();
        if (reader.at != text.size() || manifest.At("SchemaVersion").UInt() != 1)
            throw std::runtime_error("technical manifest schema/trailing bytes");
        std::map<std::string, Record> records;
        std::set<std::string> paths;
        auto& assets = manifest.At("Assets");
        if (assets.type != Json::Array || assets.array.size() > Asset::kMaxProjectCatalogAssets)
            FailCode("technical catalog cap >16384", assets.type == Json::Array
                                                         ? Core::RuntimeResultCode::CapacityExceeded
                                                         : Core::RuntimeResultCode::DataInvalid);
        struct MaterialPackageRecord {
            std::string path;
            Bytes bytes;
        };
        std::vector<MaterialPackageRecord> materialPackages;
        const auto itMatPkgs = manifest.table.find("materialPackages");
        const bool hasMaterialPackages = (itMatPkgs != manifest.table.end());
        if (hasMaterialPackages) {
            const auto& pkgs = itMatPkgs->second;
            if (pkgs.type != Json::Array || pkgs.array.size() > Asset::kMaxMaterialPackages)
                FailCode("technical materialPackages cap exceeded",
                         pkgs.type == Json::Array ? Core::RuntimeResultCode::CapacityExceeded
                                                  : Core::RuntimeResultCode::DataInvalid);
            std::set<std::array<std::uint8_t, 32>> pkgKeys;
            auto base = fs::weakly_canonical(technicalManifest.parent_path());
            for (const auto& pkg : pkgs.array) {
                Asset::ContentKey key{}, digest{};
                if (!Asset::TryParseContentKey(pkg.At("key").String(), key) ||
                    !pkgKeys.insert(key.bytes).second)
                    throw std::runtime_error("technical materialPackage key");
                if (!Asset::TryParseContentKey(pkg.At("digest").String(), digest))
                    throw std::runtime_error("technical materialPackage digest");
                const auto pkgPath = pkg.At("path").String();
                const auto byteSize = pkg.At("byteSize").UInt();
                const auto variant = pkg.At("materialVariant").UInt();
                const auto layoutVer = pkg.At("layoutVersion").UInt();
                if (!Asset::IsValidMaterialPackagePath(pkgPath.c_str()) || !byteSize || !variant ||
                    !layoutVer)
                    throw std::runtime_error("technical materialPackage descriptor");
                auto folded = pkgPath;
                std::transform(folded.begin(), folded.end(), folded.begin(), [](char c) {
                    return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c;
                });
                if (!paths.insert(folded).second)
                    throw std::runtime_error("technical materialPackage path collision");
                auto resolved = fs::weakly_canonical(base / pkgPath);
                auto relative = resolved.lexically_relative(base);
                if (relative.empty() || *relative.begin() == "..")
                    throw std::runtime_error("technical materialPackage path escape");
                Bytes raw = ReadBytes(resolved);
                if (raw.size() != byteSize ||
                    Asset::ComputeSha256({raw.data(), raw.size()}) != digest)
                    throw std::runtime_error("technical materialPackage digest/size mismatch");
                materialPackages.push_back({pkgPath, std::move(raw)});
            }
        }
        for (auto& asset : assets.array) {
            Record r;
            if (!CanonicalId(asset.At("Id").String(), r.desc.id) ||
                !Asset::TryParseContentKey(asset.At("Key").String(), r.desc.key) ||
                !Asset::TryParseContentKey(asset.At("Digest").String(), r.desc.digest))
                throw std::runtime_error("technical identity/key/digest");
            auto kind = asset.At("Kind").UInt();
            if ((kind < 1 || kind > 3) &&
                kind != static_cast<std::uint64_t>(Asset::AssetKind::Environment))
                throw std::runtime_error("technical kind");
            r.desc.kind = static_cast<Asset::AssetKind>(kind);
            r.desc.byteSize = asset.At("ByteSize").UInt();
            r.path = asset.At("Path").String();
            if (!Asset::IsPortableCookedPath(r.path.c_str()))
                throw std::runtime_error("technical path");
            auto folded = r.path;
            std::transform(folded.begin(), folded.end(), folded.begin(),
                           [](char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; });
            if (!paths.insert(folded).second)
                throw std::runtime_error("technical path collision");
            auto base = fs::weakly_canonical(technicalManifest.parent_path()),
                 path = fs::weakly_canonical(base / r.path);
            auto relative = path.lexically_relative(base);
            if (relative.empty() || *relative.begin() == "..")
                throw std::runtime_error("technical path escape");
            r.bytes = ReadBytes(path);
            Asset::CookedPayloadView view;
            Check(Asset::ValidateCookedPayload({r.bytes.data(), r.bytes.size()}, r.desc, {}, view));
            auto& deps = asset.At("Dependencies");
            if (deps.type != Json::Array || deps.array.size() > 64)
                FailCode("technical dependency array >64",
                         deps.type == Json::Array ? Core::RuntimeResultCode::CapacityExceeded
                                                  : Core::RuntimeResultCode::DataInvalid);
            for (auto& dep : deps.array) {
                Asset::AssetId id;
                if (!CanonicalId(dep.String(), id))
                    throw std::runtime_error("technical dependency UUID");
                r.dependencies.push_back(id);
            }
            if (!records.emplace(Asset::ToString(r.desc.id), std::move(r)).second)
                throw std::runtime_error("duplicate technical AssetId");
        }
        for (auto& pair : records) {
            auto& record = pair.second;
            std::vector<Asset::AssetId> actual;
            if (record.desc.kind == Asset::AssetKind::Material) {
                Asset::CookedPayloadView view;
                Check(Asset::ValidateCookedPayload({record.bytes.data(), record.bytes.size()},
                                                   record.desc, {}, view));
                Asset::CookedMaterialDesc matDesc{};
                Check(Asset::DecodeCookedMaterial(view, matDesc));
                if (matDesc.version == Asset::kCookedMaterialV2Version && view.chunkCount == 2 &&
                    view.chunks[1].tag == Asset::kChunkTagDeps) {
                    const auto& depsChunk = view.chunks[1];
                    for (std::uint32_t i = 0; i < depsChunk.count; ++i) {
                        const auto* row =
                            record.bytes.data() + depsChunk.offset + std::size_t(i) * 48;
                        Asset::AssetId depId{};
                        Asset::ContentKey depKey{};
                        std::copy_n(row, 16, depId.bytes.begin());
                        std::copy_n(row + 16, 32, depKey.bytes.begin());
                        auto dependency = records.find(Asset::ToString(depId));
                        if (dependency == records.end() ||
                            dependency->second.desc.kind != Asset::AssetKind::Texture ||
                            dependency->second.desc.key != depKey)
                            throw std::runtime_error("material texture kind/closure");
                        actual.push_back(depId);
                    }
                } else if ((matDesc.textureMask & 1u) != 0u) {
                    auto dependency = records.find(Asset::ToString(matDesc.textures[0]));
                    if (dependency == records.end() ||
                        dependency->second.desc.kind != Asset::AssetKind::Texture)
                        throw std::runtime_error("material texture kind/closure");
                    actual.push_back(matDesc.textures[0]);
                }
            } else if (record.desc.kind == Asset::AssetKind::Mesh) {
                Asset::CookedPayloadView view;
                Check(Asset::ValidateCookedPayload({record.bytes.data(), record.bytes.size()},
                                                   record.desc, {}, view));
                if (view.chunkCount == 5 && view.chunks[4].tag == Asset::kChunkTagDeps) {
                    const auto& depsChunk = view.chunks[4];
                    for (std::uint32_t i = 0; i < depsChunk.count; ++i) {
                        const auto* row =
                            record.bytes.data() + depsChunk.offset + std::size_t(i) * 48;
                        Asset::AssetId depId{};
                        Asset::ContentKey depKey{};
                        std::copy_n(row, 16, depId.bytes.begin());
                        std::copy_n(row + 16, 32, depKey.bytes.begin());
                        auto dependency = records.find(Asset::ToString(depId));
                        if (dependency == records.end() ||
                            dependency->second.desc.kind != Asset::AssetKind::Material ||
                            dependency->second.desc.key != depKey)
                            throw std::runtime_error("mesh slot material kind/closure");
                        actual.push_back(depId);
                    }
                }
            }
            if (actual != record.dependencies)
                throw std::runtime_error("technical manifest direct edges differ from payload");
        }
        // Cook referenced models and Levels recursively, retaining exact direct edges
        // in each record. Population dependencies stay separated from runtime choices.
        auto validateMeshOverrideSlots = [&](const Asset::AssetId& meshId, bool hasLegacyMat,
                                             const ModelSlotOverride* slots,
                                             std::uint32_t slotCount, bool requireLegacyIfV1) {
            auto meshRec = records.find(Asset::ToString(meshId));
            if (meshRec == records.end() || meshRec->second.desc.kind != Asset::AssetKind::Mesh)
                throw std::runtime_error("mesh asset missing or wrong kind");
            Asset::CookedPayloadView mv{};
            Check(Asset::ValidateCookedPayload(
                {meshRec->second.bytes.data(), meshRec->second.bytes.size()}, meshRec->second.desc,
                {}, mv));
            const bool isSectioned =
                mv.bytes.size >= 8 && std::memcmp(mv.bytes.data, "JETCOOK3", 8) == 0;
            if (isSectioned) {
                if (hasLegacyMat)
                    throw std::runtime_error("sectioned mesh forbids legacy singular material");
                Asset::MeshSectionsView sections{};
                Check(Asset::DecodeMeshSections(mv, sections));
                for (std::uint32_t s = 0; s < sections.slotCount; ++s) {
                    if ((sections.usedSlotMask & (1u << s)) == 0u)
                        continue;
                    const auto defId = sections.slots[s].defaultMaterial;
                    auto defRec =
                        defId.IsValid() ? records.find(Asset::ToString(defId)) : records.end();
                    if (defRec == records.end() ||
                        defRec->second.desc.kind != Asset::AssetKind::Material)
                        throw std::runtime_error("sectioned mesh used slot default missing/kind");
                }
                for (std::uint32_t k = 0; k < slotCount; ++k) {
                    bool found = false;
                    for (std::uint32_t s = 0; s < sections.slotCount; ++s)
                        if (sections.slots[s].key == slots[k].slotKey) {
                            found = true;
                            break;
                        }
                    if (!found)
                        throw std::runtime_error("override names unknown mesh slot key");
                    auto mr = records.find(Asset::ToString(slots[k].material));
                    if (mr == records.end() || mr->second.desc.kind != Asset::AssetKind::Material)
                        throw std::runtime_error("override material missing or wrong kind");
                }
            } else {
                if (requireLegacyIfV1 &&
                    (!hasLegacyMat || slotCount != 1 || slots[0].slotKey.View() != "material"))
                    throw std::runtime_error("legacy mesh requires singular material");
                for (std::uint32_t k = 0; k < slotCount; ++k) {
                    if (slots[k].slotKey.View() != "material")
                        throw std::runtime_error(
                            "legacy mesh override only allows virtual slot 'material'");
                    auto mr = records.find(Asset::ToString(slots[k].material));
                    if (mr == records.end() || mr->second.desc.kind != Asset::AssetKind::Material)
                        throw std::runtime_error("legacy mesh material missing or wrong kind");
                }
            }
        };
        std::map<std::string, std::pair<std::vector<ModelNodeDesc>, std::vector<ModelSlotOverride>>>
            decodedModels;
        auto cookModel = [&](Asset::AssetId id) {
            auto key = Asset::ToString(id);
            auto existing = records.find(key);
            if (existing != records.end()) {
                if (existing->second.desc.kind != Asset::AssetKind::ModelDocument)
                    throw std::runtime_error("model/asset identity collision");
                return;
            }
            auto source = sourceById.find(key);
            if (source == sourceById.end() ||
                source->second.kind != Asset::AssetKind::ModelDocument)
                throw std::runtime_error("missing referenced ModelDocument");
            SourceDocument modelSource;
            Check(ReadSource(root, source->second.path, modelSource));
            WorldValue mv;
            Check(DecodeWorldValue({modelSource.body.data(), modelSource.body.size()}, mv));
            auto modelStorage = std::make_unique<ModelDecodedStorage>();
            ModelDocument model{};
            Check(DecodeModelDocumentStorage(mv, *modelStorage, model));
            std::vector<Asset::AssetId> deps;
            for (std::uint32_t d = 0; d < model.dependencyCount; ++d) {
                auto depRec = records.find(Asset::ToString(model.dependencies[d].id));
                if (depRec == records.end() ||
                    depRec->second.desc.kind != model.dependencies[d].kind)
                    throw std::runtime_error("Model dependency missing/wrong kind");
                deps.push_back(model.dependencies[d].id);
            }
            for (std::uint32_t n = 0; n < model.nodeCount; ++n) {
                if (!model.nodes[n].isMesh)
                    continue;
                validateMeshOverrideSlots(
                    model.nodes[n].mesh, model.nodes[n].legacyMaterial,
                    model.overrides ? model.overrides + model.nodes[n].firstOverride : nullptr,
                    model.nodes[n].overrideCount, true);
            }
            decodedModels.emplace(
                key, std::make_pair(
                         std::vector<ModelNodeDesc>(model.nodes, model.nodes + model.nodeCount),
                         std::vector<ModelSlotOverride>(model.overrides,
                                                        model.overrides + model.overrideCount)));
            records.emplace(key, Envelope(id, Asset::AssetKind::ModelDocument, modelSource.body,
                                          std::move(deps), records, platform, 1));
        };
        std::set<std::string> cooking;
        std::function<void(Asset::AssetId)> cookLevel = [&](Asset::AssetId id) {
            auto key = Asset::ToString(id);
            auto existing = records.find(key);
            if (existing != records.end()) {
                if (existing->second.desc.kind != Asset::AssetKind::LevelDocument)
                    throw std::runtime_error("definition/technical identity collision");
                return;
            }
            if (!cooking.insert(key).second)
                throw std::runtime_error("Level opening dependency cycle");
            auto source = sourceById.find(key);
            if (source == sourceById.end() ||
                source->second.kind != Asset::AssetKind::LevelDocument)
                throw std::runtime_error("missing referenced Level");
            SourceDocument levelSource;
            Check(ReadSource(root, source->second.path, levelSource));
            WorldValue lv;
            Check(DecodeWorldValue({levelSource.body.data(), levelSource.body.size()}, lv));
            LevelDocument level;
            Check(DecodeLevelDocument(lv, level));
            std::vector<Asset::AssetId> direct{level.dependencies.begin(),
                                               level.dependencies.begin() + level.dependencyCount};
            for (auto dep : direct) {
                auto at = records.find(Asset::ToString(dep));
                if (at == records.end() || (static_cast<unsigned>(at->second.desc.kind) > 3 &&
                                            at->second.desc.kind != Asset::AssetKind::Environment))
                    throw std::runtime_error(
                        "Level population dependencies must be technical kinds 1..3 or Environment");
            }
            if (level.semanticVersion >= 4) {
                direct.assign(level.packageDeps.begin(),
                              level.packageDeps.begin() + level.packageDepCount);
                for (std::uint32_t i = 0; i < level.preparedModelCount; ++i)
                    cookModel(level.preparedModels[i]);
                for (std::uint32_t i = 0; i < level.runtimeMaterialCount; ++i) {
                    auto rm = records.find(Asset::ToString(level.runtimeMaterials[i]));
                    if (rm == records.end() || rm->second.desc.kind != Asset::AssetKind::Material)
                        throw std::runtime_error("Level runtimeMaterials entry missing/wrong kind");
                }
            }
            auto hasDirectDep = [&](Asset::AssetId dep) {
                return std::find(direct.begin(), direct.end(), dep) != direct.end();
            };
            for (std::uint32_t o = 0; o < level.objects.Size(); ++o) {
                LevelObject object;
                Check(DecodeLevelObject(level.objects.At(o), object, level.semanticVersion));
                if (object.spawn.visual.mesh.IsValid()) {
                    auto mesh = records.find(Asset::ToString(object.spawn.visual.mesh)),
                         material = records.find(Asset::ToString(object.spawn.visual.material));
                    if (mesh == records.end() || material == records.end() ||
                        mesh->second.desc.kind != Asset::AssetKind::Mesh ||
                        material->second.desc.kind != Asset::AssetKind::Material)
                        throw std::runtime_error("visual mesh/material kind");
                }
                if (object.hasModel) {
                    cookModel(object.modelAsset);
                    const auto& modelPair = decodedModels.at(Asset::ToString(object.modelAsset));
                    const auto& mNodes = modelPair.first;
                    if (1 + mNodes.size() + object.components.Size() > 64)
                        FailCode("owner combined root + model + components exceeds 64 (" +
                                     Asset::ToString(object.localId) + ")",
                                 Core::RuntimeResultCode::CapacityExceeded);
                    for (std::uint32_t c = 0; c < object.components.Size(); ++c) {
                        LevelComponent comp;
                        Check(DecodeLevelComponent(object.components.At(c), comp));
                        for (const auto& mn : mNodes)
                            if (mn.name.View() == comp.key)
                                throw std::runtime_error(
                                    "object component key collides with model node key");
                        if (comp.hasScene && comp.parent != "@root") {
                            bool parentOk = false;
                            for (const auto& mn : mNodes)
                                if (mn.name.View() == comp.parent) {
                                    parentOk = true;
                                    break;
                                }
                            for (std::uint32_t c2 = 0; !parentOk && c2 < object.components.Size();
                                 ++c2) {
                                LevelComponent other;
                                if (DecodeLevelComponent(object.components.At(c2), other) &&
                                    other.key == comp.parent)
                                    parentOk = true;
                            }
                            if (!parentOk)
                                throw std::runtime_error("object component dangling parent");
                        }
                    }
                    if (object.nodeOverrides) {
                        for (std::uint32_t ovIdx = 0; ovIdx < object.nodeOverrides.Size();
                             ++ovIdx) {
                            LevelNodeOverride ov{};
                            Check(DecodeLevelNodeOverride(object.nodeOverrides.At(ovIdx), ov));
                            const ModelNodeDesc* target = nullptr;
                            for (const auto& mn : mNodes)
                                if (mn.name == ov.node) {
                                    target = &mn;
                                    break;
                                }
                            if (!target)
                                throw std::runtime_error(
                                    "nodeOverride references unknown model node");
                            if (!target->isMesh && (ov.hasVisible || ov.materialCount > 0))
                                throw std::runtime_error(
                                    "scene node forbids visible/materials overrides");
                            if (ov.materialCount > 0) {
                                validateMeshOverrideSlots(target->mesh, false, ov.materials.data(),
                                                          ov.materialCount, false);
                            }
                        }
                    }
                }
                for (std::uint32_t c = 0; c < object.components.Size(); ++c) {
                    LevelComponent comp;
                    Check(DecodeLevelComponent(object.components.At(c), comp));
                    if (comp.type == "jet.mesh" && comp.dataVersion == 2) {
                        if (level.semanticVersion < 4)
                            throw std::runtime_error(
                                "jet.mesh dataVersion 2 requires Level version 4");
                        if (comp.data.Kind() != WorldValueKind::Table)
                            throw std::runtime_error("jet.mesh dataVersion 2 requires table data");
                        for (std::uint32_t k = 0; k < comp.data.Size(); ++k) {
                            const auto keyName = comp.data.Key(k);
                            if (keyName != "mesh" && keyName != "visible" && keyName != "materials")
                                throw std::runtime_error("jet.mesh dataVersion 2 unknown field");
                        }
                        if (auto vis = comp.data.Get("visible")) {
                            bool b = true;
                            if (!vis.Boolean(b))
                                throw std::runtime_error("jet.mesh dataVersion 2 visible boolean");
                        }
                        std::string_view meshText;
                        Asset::AssetId meshId{};
                        if (!comp.data.Get("mesh").String(meshText) ||
                            !CanonicalId(meshText, meshId) || !hasDirectDep(meshId))
                            throw std::runtime_error("jet.mesh v2 mesh missing/undeclared");
                        auto meshRec = records.find(Asset::ToString(meshId));
                        if (meshRec == records.end() ||
                            meshRec->second.desc.kind != Asset::AssetKind::Mesh)
                            throw std::runtime_error("jet.mesh v2 mesh kind");
                        Asset::CookedPayloadView mv{};
                        Check(Asset::ValidateCookedPayload(
                            {meshRec->second.bytes.data(), meshRec->second.bytes.size()},
                            meshRec->second.desc, {}, mv));
                        Asset::MeshSectionsView sections{};
                        Check(Asset::DecodeMeshSections(mv, sections));
                        for (std::uint32_t s = 0; s < sections.slotCount; ++s) {
                            if ((sections.usedSlotMask & (1u << s)) == 0u)
                                continue;
                            const auto defId = sections.slots[s].defaultMaterial;
                            auto defRec = defId.IsValid() ? records.find(Asset::ToString(defId))
                                                          : records.end();
                            if (defRec == records.end() ||
                                defRec->second.desc.kind != Asset::AssetKind::Material)
                                throw std::runtime_error(
                                    "jet.mesh v2 used slot default material missing/kind");
                        }
                        if (auto mats = comp.data.Get("materials")) {
                            if (mats.Kind() != WorldValueKind::Table ||
                                mats.Size() > Asset::kMaxMeshSlots)
                                FailCode("jet.mesh v2 materials overrides must be <=32 slots",
                                         mats.Kind() == WorldValueKind::Table
                                             ? Core::RuntimeResultCode::CapacityExceeded
                                             : Core::RuntimeResultCode::DataInvalid);
                            for (std::uint32_t m = 0; m < mats.Size(); ++m) {
                                Asset::MeshSlotKey parsedKey{};
                                const auto slotText = mats.Key(m);
                                if (!Asset::TryMakeMeshSlotKey(slotText, parsedKey))
                                    throw std::runtime_error("jet.mesh v2 invalid slot key");
                                bool knownSlot = false;
                                for (std::uint32_t s = 0; s < sections.slotCount; ++s)
                                    if (sections.slots[s].key.View() == parsedKey.View()) {
                                        knownSlot = true;
                                        break;
                                    }
                                if (!knownSlot)
                                    throw std::runtime_error(
                                        "jet.mesh v2 override references unknown slot key");
                                std::string_view matText;
                                Asset::AssetId matId{};
                                if (!mats.At(m).String(matText) || !CanonicalId(matText, matId) ||
                                    !hasDirectDep(matId))
                                    throw std::runtime_error(
                                        "jet.mesh v2 override material missing/undeclared");
                                auto matRec = records.find(Asset::ToString(matId));
                                if (matRec == records.end() ||
                                    matRec->second.desc.kind != Asset::AssetKind::Material)
                                    throw std::runtime_error("jet.mesh v2 override material kind");
                            }
                        }
                    } else if (comp.type == "jet.mesh" && comp.dataVersion == 1) {
                        if (comp.data.Kind() == WorldValueKind::Table) {
                            std::string_view meshText;
                            Asset::AssetId meshId{};
                            if (comp.data.Get("mesh").String(meshText) &&
                                CanonicalId(meshText, meshId)) {
                                auto meshRec = records.find(Asset::ToString(meshId));
                                if (meshRec != records.end() &&
                                    meshRec->second.desc.kind == Asset::AssetKind::Mesh &&
                                    meshRec->second.bytes.size() >= 8 &&
                                    std::memcmp(meshRec->second.bytes.data(), "JETCOOK3", 8) == 0) {
                                    throw std::runtime_error(
                                        "jet.mesh dataVersion 1 cannot reference sectioned "
                                        "JETCOOK3 mesh; use dataVersion 2 with [materials] "
                                        "overrides");
                                }
                            }
                        }
                    }
                }
            }
            for (unsigned i = 0; i < level.initialStreamingCount; ++i) {
                cookLevel(level.initialStreamingLevels[i]);
                direct.push_back(level.initialStreamingLevels[i]);
            }
            if (direct.size() > 64)
                FailCode("Level direct dependency cap >64 (" + key + ")",
                         Core::RuntimeResultCode::CapacityExceeded);
            records.emplace(key, Envelope(id, Asset::AssetKind::LevelDocument, levelSource.body,
                                          direct, records, platform, level.semanticVersion));
            cooking.erase(key);
        };
        auto roots = AdditionalRoots(root, startup.levelRoot, includeOptInModels);
        roots.insert(roots.begin(), startup.GamePath());
        std::set<std::string> cookedRoots;
        for (const auto& path : roots) {
            Asset::AssetId rootId;
            Check(ReadIdentity(root, path, startup.RootKind(), rootId));
            if (!cookedRoots.insert(Asset::ToString(rootId)).second)
                continue;
            if (startup.levelRoot) {
                cookLevel(rootId);
                continue;
            }
            SourceDocument worldSource;
            Check(ReadSource(root, path, worldSource));
            WorldValue wv;
            Check(DecodeWorldValue({worldSource.body.data(), worldSource.body.size()}, wv));
            WorldDocument world;
            Check(DecodeWorldDocument(wv, world));
            std::vector<Asset::AssetId> levelIds;
            for (std::uint32_t i = 0; i < world.count; ++i) {
                auto id = world.levels[i].asset;
                levelIds.push_back(id);
                cookLevel(id);
            }
            if (world.viewpoint.present) {
                auto& record =
                    records.at(Asset::ToString(world.levels[world.viewpoint.slot].asset));
                WorldValue lv;
                Check(
                    DecodeWorldValue({record.bytes.data() + 160,
                                      record.bytes.size() - 160 - record.dependencies.size() * 48},
                                     lv));
                LevelDocument level;
                Check(DecodeLevelDocument(lv, level));
                bool found = false;
                for (std::uint32_t i = 0; i < level.objects.Size(); ++i) {
                    LevelObject object;
                    Check(DecodeLevelObject(level.objects.At(i), object, level.semanticVersion));
                    if (object.localId == world.viewpoint.object)
                        found = true;
                }
                if (!found)
                    throw std::runtime_error("viewpoint local object not found");
            }
            if (!records
                     .emplace(Asset::ToString(rootId),
                              Envelope(rootId, Asset::AssetKind::WorldDocument, worldSource.body,
                                       levelIds, records, platform))
                     .second)
                throw std::runtime_error("duplicate World AssetId");
        }
        std::set<std::string> visiting;
        std::function<void(const std::string&)> select = [&](const std::string& id) {
            auto at = records.find(id);
            if (at == records.end())
                throw std::runtime_error("package missing dependency " + id);
            if (visiting.count(id))
                throw std::runtime_error("package dependency cycle");
            if (at->second.selected)
                return;
            visiting.insert(id);
            for (auto dep : at->second.dependencies)
                select(Asset::ToString(dep));
            visiting.erase(id);
            at->second.selected = true;
        };
        for (auto& id : cookedRoots)
            select(id);
        std::vector<const Record*> selected;
        for (auto& pair : records)
            if (pair.second.selected)
                selected.push_back(&pair.second);
        if (selected.size() > Asset::kMaxProjectCatalogAssets)
            FailCode("merged catalog >16384 files", Core::RuntimeResultCode::CapacityExceeded);
        const auto itShaders = manifest.table.find("Shaders");
        Json emptyShaders;
        emptyShaders.type = Json::Array;
        const auto& shaders =
            (itShaders != manifest.table.end()) ? itShaders->second : emptyShaders;
        if (shaders.type != Json::Array || shaders.array.size() > 2)
            FailCode("merged shader cap >2", shaders.type == Json::Array
                                                 ? Core::RuntimeResultCode::CapacityExceeded
                                                 : Core::RuntimeResultCode::DataInvalid);
        Asset::AssetId boot;
        Check(ReadIdentity(root, startup.GamePath(), startup.RootKind(), boot));
        std::string result =
            "{\"SchemaVersion\":" + std::to_string(startup.levelRoot ? 2 : 1) +
            ",\"Profile\":" + Q(std::string("LevelStreaming-") + std::string(platform)) + "," +
            Q(startup.levelRoot ? "StartupLevel" : "StartupWorld") + ":" +
            Q(Asset::ToString(boot)) + "," + Q(startup.levelRoot ? "LevelRoots" : "WorldRoots") +
            ":[";
        bool first = true;
        for (auto& id : cookedRoots) {
            if (!first)
                result += ',';
            first = false;
            result += Q(id);
        }
        result += "],\"Assets\":[";
        std::string index;
        for (std::size_t i = 0; i < selected.size(); ++i) {
            const auto& r = *selected[i];
            if (i)
                result += ',';
            result += RecordJson(r);
            index += r.path + " " + std::to_string(static_cast<unsigned>(r.desc.kind)) + " " +
                     Asset::ToString(r.desc.id) + " " + Asset::ToString(r.desc.key) + " " +
                     Asset::ToString(r.desc.digest) + " " + std::to_string(r.desc.byteSize) + "\n";
        }
        result += "],\"Shaders\":" + JsonText(shaders);
        if (hasMaterialPackages)
            result += ",\"materialPackages\":" + JsonText(itMatPkgs->second);
        result += "}\n";
        // Validate the complete closure before writing any success marker. The
        // caller stages this directory transactionally before package replace.
        bool unchanged = fs::is_regular_file(output / "manifest.json");
        if (unchanged) {
            auto prior = ReadBytes(output / "manifest.json", 64 * 1024 * 1024);
            unchanged = std::string_view(reinterpret_cast<const char*>(prior.data()),
                                         prior.size()) == result;
        }
        for (auto* record : selected)
            if (unchanged)
                unchanged = fs::is_regular_file(output / record->path) &&
                            ReadBytes(output / record->path) == record->bytes;
        for (const auto& mp : materialPackages)
            if (unchanged)
                unchanged = fs::is_regular_file(output / mp.path) &&
                            ReadBytes(output / mp.path) == mp.bytes;
        if (unchanged)
            return Core::RuntimeResult::Success();
        static std::uint64_t sequence = 0;
        auto pending = output;
        pending += ".pending-" + std::to_string(++sequence) + ".tmp";
        auto previous = output;
        previous += ".previous.tmp";
        if (fs::exists(pending) || fs::exists(previous))
            throw std::runtime_error("interrupted cook transaction requires inspection");
        struct PendingCleanup {
            fs::path path;
            ~PendingCleanup() {
                std::error_code ec;
                fs::remove_all(path, ec);
            }
        } cleanup{pending};
        for (auto* record : selected) {
            auto destination = pending / record->path;
            WriteBytes(destination, record->bytes);
            if (fs::is_regular_file(output / record->path) &&
                ReadBytes(output / record->path) == record->bytes)
                fs::last_write_time(destination, fs::last_write_time(output / record->path));
        }
        for (const auto& mp : materialPackages) {
            auto destination = pending / mp.path;
            WriteBytes(destination, mp.bytes);
            if (fs::is_regular_file(output / mp.path) && ReadBytes(output / mp.path) == mp.bytes)
                fs::last_write_time(destination, fs::last_write_time(output / mp.path));
        }
        Check(WriteChanged(pending / "index.txt", index));
        Check(WriteChanged(pending / "manifest.json", result));
        const bool existing = fs::exists(output);
        if (existing)
            fs::rename(output, previous);
        try {
            fs::rename(pending, output);
        } catch (...) {
            if (existing)
                fs::rename(previous, output);
            throw;
        }
        if (existing) {
            std::error_code ignored;
            fs::remove_all(previous, ignored);
        }
        return Core::RuntimeResult::Success();
    } catch (const CookResultError& e) {
        return DocumentError(std::string("Cook: ") + e.what(), e.code);
    } catch (const std::exception& e) {
        return DocumentError(std::string("Cook: ") + e.what());
    }
}
}
