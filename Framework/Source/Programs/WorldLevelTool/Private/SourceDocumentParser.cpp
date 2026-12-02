#include "SourceDocumentParser.h"
#include "StartupConfigParser.h"
#include "ModelDocument.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <set>
#include <sstream>
namespace JetEngine::SceneFramework::Host {
namespace {
void U32(std::vector<std::uint8_t>& out, std::uint32_t n) {
    for (unsigned i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>(n >> (8 * i)));
}
bool Encode(const toml::node& value, std::vector<std::uint8_t>& out, unsigned depth = 0) {
    if (depth > 16 || out.size() > 1024 * 1024)
        return false;
    if (auto* v = value.as_boolean()) {
        out.push_back(1);
        out.push_back(v->get() ? 1 : 0);
    } else if (auto* v = value.as_integer()) {
        out.push_back(2);
        auto n = static_cast<std::uint64_t>(v->get());
        for (unsigned i = 0; i < 8; ++i)
            out.push_back(static_cast<std::uint8_t>(n >> (8 * i)));
    } else if (auto* v = value.as_floating_point()) {
        double number = v->get();
        if (!std::isfinite(number))
            return false;
        out.push_back(3);
        std::uint64_t bits;
        std::memcpy(&bits, &number, 8);
        for (unsigned i = 0; i < 8; ++i)
            out.push_back(static_cast<std::uint8_t>(bits >> (8 * i)));
    } else if (auto* v = value.as_string()) {
        auto& s = v->get();
        if (s.size() > 4096 || !ValidUtf8(s))
            return false;
        out.push_back(4);
        U32(out, static_cast<std::uint32_t>(s.size()));
        out.insert(out.end(), s.begin(), s.end());
    } else if (auto* a = value.as_array()) {
        out.push_back(5);
        U32(out, static_cast<std::uint32_t>(a->size()));
        for (auto& item : *a)
            if (!Encode(item, out, depth + 1))
                return false;
    } else if (auto* table = value.as_table()) {
        out.push_back(6);
        U32(out, static_cast<std::uint32_t>(table->size()));
        for (auto& pair : *table) {
            auto key = pair.first.str();
            if (key.size() > 64 || !ValidUtf8(key))
                return false;
            U32(out, static_cast<std::uint32_t>(key.size()));
            out.insert(out.end(), key.begin(), key.end());
            if (!Encode(pair.second, out, depth + 1))
                return false;
        }
    } else
        return false;
    return out.size() <= 1024 * 1024;
}
bool NormalizeFloats(toml::table& t, std::initializer_list<const char*> keys) {
    for (auto key : keys) {
        auto v = t[key].value<double>();
        if (!v || !std::isfinite(*v) || !std::isfinite(static_cast<float>(*v)))
            return false;
        t.insert_or_assign(key, double(static_cast<float>(*v)));
    }
    return true;
}
bool NormalizeOptionalFloats(toml::table& t, std::initializer_list<const char*> keys) {
    for (auto key : keys) {
        if (!t.contains(key))
            continue;
        auto v = t[key].value<double>();
        if (!v || !std::isfinite(*v) || !std::isfinite(static_cast<float>(*v)))
            return false;
        t.insert_or_assign(key, double(static_cast<float>(*v)));
    }
    return true;
}
bool NormalizeOptionalFloatArray(toml::table& t, const char* key, std::size_t expectedSize) {
    if (!t.contains(key))
        return true;
    auto* values = t[key].as_array();
    if (!values || values->size() != expectedSize)
        return false;
    toml::array normalized;
    for (auto& value : *values) {
        auto v = value.value<double>();
        if (!v || !std::isfinite(*v) || !std::isfinite(static_cast<float>(*v)))
            return false;
        normalized.push_back(double(static_cast<float>(*v)));
    }
    t.insert_or_assign(key, std::move(normalized));
    return true;
}
bool NormalizeTransform(toml::table& transform) {
    for (auto key : {"translation", "rotation", "scale"}) {
        auto* values = transform[key].as_array();
        if (!values)
            return false;
        toml::array normalized;
        for (auto& value : *values) {
            auto v = value.value<double>();
            if (!v || !std::isfinite(*v) || !std::isfinite(static_cast<float>(*v)))
                return false;
            normalized.push_back(double(static_cast<float>(*v)));
        }
        transform.insert_or_assign(key, std::move(normalized));
    }
    return true;
}
bool Normalize(toml::table& table, Asset::AssetKind kind, std::string& detail) {
    if (kind == Asset::AssetKind::ModelDocument) {
        if (auto* nodes = table["nodes"].as_array()) {
            for (std::size_t i = 0; i < nodes->size(); ++i) {
                auto* t = (*nodes)[i].as_table();
                if (!t) {
                    detail = "Model node #" + std::to_string(i) + " table";
                    return false;
                }
                auto* transform = (*t)["transform"].as_table();
                if (!transform || !NormalizeTransform(*transform)) {
                    auto nk = (*t)["key"].value<std::string>().value_or("");
                    detail = "Model node #" + std::to_string(i) +
                             (nk.empty() ? "" : " (" + nk.substr(0, 32) + ")") +
                             " transform finite float32";
                    return false;
                }
            }
        }
        return true;
    }
    const auto levelVersion = table["version"].value<std::int64_t>();
    const bool componentSchema = kind == Asset::AssetKind::LevelDocument && levelVersion &&
                                 (*levelVersion == 3 || *levelVersion == 4 || *levelVersion == 5);
    if (!componentSchema) {
        if (auto* vp = table["viewpoint"].as_table()) {
            if (!NormalizeFloats(*vp, {"verticalFovRadians", "nearPlane", "farPlane"}) ||
                !NormalizeOptionalFloats(*vp, {"exposureEv100"})) {
                detail = "Viewpoint finite float32 projection";
                return false;
            }
        }
    }
    if (kind == Asset::AssetKind::LevelDocument) {
        if (auto* objects = table["objects"].as_array()) {
            for (std::size_t oi = 0; oi < objects->size(); ++oi) {
                auto* t = (*objects)[oi].as_table();
                if (!t) {
                    detail = "Object #" + std::to_string(oi) + " table";
                    return false;
                }
                auto* transform = (*t)["transform"].as_table();
                if (!transform || !NormalizeTransform(*transform)) {
                    detail = "Object #" + std::to_string(oi) + " transform finite float32";
                    return false;
                }
                if (componentSchema) {
                    if (auto* components = (*t)["components"].as_array()) {
                        for (std::size_t ci = 0; ci < components->size(); ++ci) {
                            auto* c = (*components)[ci].as_table();
                            if (!c) {
                                detail = "Object #" + std::to_string(oi) + " component #" +
                                         std::to_string(ci);
                                return false;
                            }
                            const auto ck = (*c)["key"].value<std::string>().value_or("");
                            if (auto* scene = (*c)["scene"].as_table()) {
                                if (auto* local = (*scene)["transform"].as_table()) {
                                    if (!NormalizeTransform(*local)) {
                                        detail = "Object #" + std::to_string(oi) + " component " +
                                                 (ck.empty() ? "#" + std::to_string(ci)
                                                             : ck.substr(0, 32)) +
                                                 " transform";
                                        return false;
                                    }
                                }
                            }
                            const auto compType = (*c)["type"].value<std::string>().value_or("");
                            if (auto* data = (*c)["data"].as_table()) {
                                if (compType == "jet.camera") {
                                    if (!NormalizeFloats(*data, {"verticalFovRadians", "nearPlane",
                                                                 "farPlane"}) ||
                                        !NormalizeOptionalFloats(*data, {"exposureEv100"})) {
                                        detail = "Object #" + std::to_string(oi) + " camera " +
                                                 (ck.empty() ? "#" + std::to_string(ci)
                                                             : ck.substr(0, 32)) +
                                                 " projection";
                                        return false;
                                    }
                                } else if (compType == "jet.directionalLight") {
                                    if (!NormalizeOptionalFloats(
                                            *data, {"intensityLux", "shadowDistance"}) ||
                                        !NormalizeOptionalFloatArray(*data, "color", 3)) {
                                        detail = "Object #" + std::to_string(oi) +
                                                 " directionalLight " +
                                                 (ck.empty() ? "#" + std::to_string(ci)
                                                             : ck.substr(0, 32)) +
                                                 " float32";
                                        return false;
                                    }
                                } else if (compType == "jet.pointLight") {
                                    if (!NormalizeOptionalFloats(
                                            *data, {"intensityLumens", "falloffRadius"}) ||
                                        !NormalizeOptionalFloatArray(*data, "color", 3)) {
                                        detail = "Object #" + std::to_string(oi) + " pointLight " +
                                                 (ck.empty() ? "#" + std::to_string(ci)
                                                             : ck.substr(0, 32)) +
                                                 " float32";
                                        return false;
                                    }
                                } else if (compType == "jet.spotLight") {
                                    if (!NormalizeOptionalFloats(
                                            *data, {"intensityLumens", "falloffRadius",
                                                    "innerConeRadians", "outerConeRadians"}) ||
                                        !NormalizeOptionalFloatArray(*data, "color", 3)) {
                                        detail = "Object #" + std::to_string(oi) + " spotLight " +
                                                 (ck.empty() ? "#" + std::to_string(ci)
                                                             : ck.substr(0, 32)) +
                                                 " float32";
                                        return false;
                                    }
                                } else if (compType == "jet.skyLight") {
                                    if (!NormalizeOptionalFloats(*data,
                                                                 {"intensityLux", "yawRadians"}) ||
                                        !NormalizeOptionalFloatArray(*data, "solidColor", 4)) {
                                        detail = "Object #" + std::to_string(oi) + " skyLight " +
                                                 (ck.empty() ? "#" + std::to_string(ci)
                                                             : ck.substr(0, 32)) +
                                                 " float32";
                                        return false;
                                    }
                                }
                            }
                        }
                    }
                }
                if (levelVersion && *levelVersion >= 4) {
                    if (auto* model = (*t)["model"].as_table()) {
                        if (auto* ovs = (*model)["nodeOverrides"].as_array()) {
                            for (std::size_t ri = 0; ri < ovs->size(); ++ri) {
                                auto* o = (*ovs)[ri].as_table();
                                if (!o) {
                                    detail = "Object #" + std::to_string(oi) + " nodeOverride #" +
                                             std::to_string(ri);
                                    return false;
                                }
                                if (auto* ot = (*o)["transform"].as_table()) {
                                    if (!NormalizeTransform(*ot)) {
                                        const auto nk =
                                            (*o)["node"].value<std::string>().value_or("");
                                        detail = "Object #" + std::to_string(oi) +
                                                 " nodeOverride " +
                                                 (nk.empty() ? "#" + std::to_string(ri)
                                                             : nk.substr(0, 32)) +
                                                 " transform";
                                        return false;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return true;
}

bool EndsWith(std::string_view text, std::string_view suffix) noexcept {
    return text.size() >= suffix.size() && text.substr(text.size() - suffix.size()) == suffix;
}

bool IsTechnicalAssetPath(std::string_view path) noexcept {
    return PortableSourcePath(path) &&
           (EndsWith(path, ".jetmesh") || EndsWith(path, ".jetmat") || EndsWith(path, ".jettex") ||
            EndsWith(path, ".jetenv"));
}

Core::RuntimeResult ResolvePathString(std::string_view path, std::string_view requiredSuffix,
                                      const ResolveSource& resolve, Asset::AssetId& outId,
                                      std::string_view fieldName) {
    if (!PortableSourcePath(path)) {
        return DocumentError("Expected portable Content/... path for " + std::string(fieldName));
    }
    if (!requiredSuffix.empty()) {
        if (!EndsWith(path, requiredSuffix)) {
            return DocumentError("Expected " + std::string(requiredSuffix) + " path for " +
                                 std::string(fieldName));
        }
    } else if (!IsTechnicalAssetPath(path)) {
        return DocumentError("Expected .jetmesh/.jetmat/.jettex path for " +
                             std::string(fieldName));
    }
    if (!resolve) {
        return DocumentError("Missing path resolver for " + std::string(fieldName));
    }
    Asset::AssetId id{};
    auto r = resolve(path, id);
    if (!r)
        return r;
    if (!id.IsValid()) {
        return DocumentError("Resolved invalid AssetId for " + std::string(fieldName));
    }
    outId = id;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ResolveTableField(toml::table& table, std::string_view key,
                                      const ResolveSource& resolve, std::string_view suffix,
                                      Asset::AssetId* outId = nullptr) {
    auto path = table[key].value<std::string>();
    if (!path)
        return DocumentError("Missing string path for field " + std::string(key));
    Asset::AssetId id{};
    auto r = ResolvePathString(*path, suffix, resolve, id, key);
    if (!r)
        return r;
    table.insert_or_assign(key, Asset::ToString(id));
    if (outId)
        *outId = id;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ResolveMaterialsTable(toml::table& matsTable, const ResolveSource& resolve,
                                          std::vector<Asset::AssetId>* collectDeps,
                                          std::string_view fieldPrefix) {
    for (auto& [slotKey, node] : matsTable) {
        auto path = node.value<std::string>();
        if (!path) {
            return DocumentError(std::string(fieldPrefix) + "." + std::string(slotKey.str()) +
                                 " must be a string path");
        }
        Asset::AssetId id{};
        auto r = ResolvePathString(*path, ".jetmat", resolve, id,
                                   std::string(fieldPrefix) + "." + std::string(slotKey.str()));
        if (!r)
            return r;
        if (auto* s = node.as_string()) {
            *s = Asset::ToString(id);
        }
        if (collectDeps) {
            collectDeps->push_back(id);
        }
    }
    return Core::RuntimeResult::Success();
}

const char* ExpectedFormatForKind(Asset::AssetKind kind) noexcept {
    switch (kind) {
    case Asset::AssetKind::WorldDocument:
        return "jetworld";
    case Asset::AssetKind::LevelDocument:
        return "jetlevel";
    case Asset::AssetKind::ModelDocument:
        return "jetmodel";
    case Asset::AssetKind::Material:
        return "jetmat";
    default:
        return nullptr;
    }
}

} // namespace

Core::RuntimeResult ParseEmbeddedAssetId(std::string_view text, Asset::AssetKind expectedKind,
                                         Asset::AssetId& outId) {
    const char* expectedFormat = ExpectedFormatForKind(expectedKind);
    if (!expectedFormat) {
        return DocumentError("Unsupported TOML asset kind for embedded assetId");
    }
    if (text.size() >= 3 && text.substr(0, 3) == "\xef\xbb\xbf")
        text.remove_prefix(3);
    if (text.size() > 1024 * 1024 || !ValidUtf8(text)) {
        return DocumentError("Source UTF-8/1 MiB limit",
                             text.size() > 1024 * 1024 ? Core::RuntimeResultCode::CapacityExceeded
                                                       : Core::RuntimeResultCode::DataInvalid);
    }
    auto parsed = toml::parse(text);
    if (!parsed) {
        return DocumentError("Source TOML 1.0 parse: " +
                             std::string(parsed.error().description()).substr(0, 128));
    }
    const auto& t = parsed.table();
    auto format = t["format"].value<std::string>();
    auto idStr = t["assetId"].value<std::string>();
    Asset::AssetId next{};
    if (!format || *format != expectedFormat || !idStr || !CanonicalId(*idStr, next)) {
        return DocumentError("Embedded format/assetId invalid or missing");
    }
    outId = next;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ParseSource(std::string_view text, Asset::AssetKind kind,
                                const ResolveSource& resolve, SourceDocument& out) {
    if (text.size() >= 3 && text.substr(0, 3) == "\xef\xbb\xbf")
        text.remove_prefix(3);
    if (text.size() > 1024 * 1024 || !ValidUtf8(text)) {
        return DocumentError("Source UTF-8/1 MiB limit",
                             text.size() > 1024 * 1024 ? Core::RuntimeResultCode::CapacityExceeded
                                                       : Core::RuntimeResultCode::DataInvalid);
    }
    auto parsed = toml::parse(text);
    if (!parsed) {
        return DocumentError("Source TOML 1.0 parse: " +
                             std::string(parsed.error().description()).substr(0, 128));
    }
    auto table = std::move(parsed).table();
    if (kind != Asset::AssetKind::WorldDocument && kind != Asset::AssetKind::LevelDocument &&
        kind != Asset::AssetKind::ModelDocument) {
        return DocumentError("Source kind");
    }

    // Validate embedded top-level assetId
    auto idStr = table["assetId"].value<std::string>();
    Asset::AssetId embeddedId{};
    if (!idStr || !CanonicalId(*idStr, embeddedId)) {
        return DocumentError("Missing or invalid top-level embedded assetId");
    }

    std::string normDetail;
    if (!Normalize(table, kind, normDetail)) {
        return DocumentError(normDetail.empty() ? "Source finite float32 transform/projection"
                                                : normDetail);
    }

    SourceDocument next;
    next.kind = kind;
    next.assetId = embeddedId;
    {
        std::ostringstream source;
        source << toml::toml_formatter{table} << '\n';
        next.canonical = source.str();
    }

    // Strip authoring-only top-level assetId before encoding the runtime WorldValue body.
    table.erase("assetId");

    if (kind == Asset::AssetKind::WorldDocument) {
        auto r = ResolveTableField(table, "persistentLevel", resolve, ".jetlevel");
        if (!r)
            return r;
        if (auto* slots = table["levels"].as_array()) {
            for (auto& slot : *slots) {
                auto* entry = slot.as_table();
                if (!entry)
                    return DocumentError("World levels entry");
                r = ResolveTableField(*entry, "asset", resolve, ".jetlevel");
                if (!r)
                    return r;
            }
        }
    } else if (kind == Asset::AssetKind::ModelDocument) {
        if (auto* nodes = table["nodes"].as_array()) {
            for (auto& nodeVal : *nodes) {
                auto* nt = nodeVal.as_table();
                if (!nt)
                    continue;
                const auto nodeKind = (*nt)["kind"].value<std::string>();
                if (nodeKind && *nodeKind == "mesh") {
                    if (nt->contains("mesh")) {
                        auto r = ResolveTableField(*nt, "mesh", resolve, ".jetmesh");
                        if (!r)
                            return r;
                    }
                    if (nt->contains("material")) {
                        auto r = ResolveTableField(*nt, "material", resolve, ".jetmat");
                        if (!r)
                            return r;
                    }
                    if (auto* mats = (*nt)["materials"].as_table()) {
                        auto r = ResolveMaterialsTable(*mats, resolve, nullptr, "nodes.materials");
                        if (!r)
                            return r;
                    }
                }
            }
        }
    } else if (kind == Asset::AssetKind::LevelDocument) {
        const auto version = table["version"].value<std::int64_t>();
        if (auto* initial = table["initialStreamingLevels"].as_array()) {
            if (!version || (*version != 2 && *version != 3 && *version != 4 && *version != 5) ||
                initial->size() > 3) {
                return DocumentError("Level initial streams require v2/v3/v4/v5 and <=3 entries");
            }
            toml::array ids;
            for (auto& entry : *initial) {
                auto path = entry.value<std::string>();
                if (!path)
                    return DocumentError("Level initial stream path must be string");
                Asset::AssetId id{};
                auto r =
                    ResolvePathString(*path, ".jetlevel", resolve, id, "initialStreamingLevels");
                if (!r)
                    return r;
                ids.push_back(Asset::ToString(id));
            }
            table.insert_or_assign("initialStreamingLevels", std::move(ids));
        }

        // Resolve explicit dependencies (optional — auto-inferred from [[objects]] as well)
        std::vector<Asset::AssetId> resolvedDeps;
        std::set<std::array<std::uint8_t, 16>> depSet;
        if (table.contains("dependencies")) {
            auto* depsArr = table["dependencies"].as_array();
            if (!depsArr)
                return DocumentError("Level dependencies must be an array");
            if (depsArr->size() > 64)
                return DocumentError("Level dependency cap",
                                     Core::RuntimeResultCode::CapacityExceeded);
            for (auto& entry : *depsArr) {
                auto path = entry.value<std::string>();
                if (!path)
                    return DocumentError("Level dependency entry must be a Content/... path");
                Asset::AssetId id{};
                auto r = ResolvePathString(*path, "", resolve, id, "dependencies");
                if (!r)
                    return r;
                if (!depSet.insert(id.bytes).second) {
                    return DocumentError("Level duplicate dependency");
                }
                resolvedDeps.push_back(id);
            }
        }

        // Resolve explicit preparedModels (v4+)
        std::vector<Asset::AssetId> resolvedPreparedModels;
        std::set<std::array<std::uint8_t, 16>> preparedModelSet;
        if (version && *version >= 4) {
            if (table.contains("preparedModels")) {
                auto* pms = table["preparedModels"].as_array();
                if (!pms)
                    return DocumentError("Level v4 preparedModels must be an array");
                if (pms->size() > 64)
                    return DocumentError("Level v4 preparedModels cap",
                                         Core::RuntimeResultCode::CapacityExceeded);
                for (auto& entry : *pms) {
                    auto path = entry.value<std::string>();
                    if (!path)
                        return DocumentError("Level v4 preparedModels entry must be string");
                    Asset::AssetId id{};
                    auto r = ResolvePathString(*path, ".jetmodel", resolve, id, "preparedModels");
                    if (!r)
                        return r;
                    if (!preparedModelSet.insert(id.bytes).second) {
                        return DocumentError("Level v4 duplicate preparedModel");
                    }
                    resolvedPreparedModels.push_back(id);
                }
            }
            if (table.contains("runtimeMaterials")) {
                auto* rms = table["runtimeMaterials"].as_array();
                if (!rms)
                    return DocumentError("Level v4 runtimeMaterials must be an array");
                if (rms->size() > 64)
                    return DocumentError("Level v4 runtimeMaterials cap",
                                         Core::RuntimeResultCode::CapacityExceeded);
                toml::array rmIds;
                for (auto& entry : *rms) {
                    auto path = entry.value<std::string>();
                    if (!path)
                        return DocumentError("Level v4 runtimeMaterials entry must be string");
                    Asset::AssetId id{};
                    auto r = ResolvePathString(*path, ".jetmat", resolve, id, "runtimeMaterials");
                    if (!r)
                        return r;
                    rmIds.push_back(Asset::ToString(id));
                }
                table.insert_or_assign("runtimeMaterials", std::move(rmIds));
            }
        }

        // Walk [[objects]] to resolve all Content/... paths and auto-infer dependencies & preparedModels
        std::vector<Asset::AssetId> inferredDeps;
        std::vector<Asset::AssetId> inferredModels;
        if (auto* objs = table["objects"].as_array()) {
            for (auto& object : *objs) {
                auto* ot = object.as_table();
                if (!ot)
                    continue;

                // Legacy v1/v2 visual
                if (auto* visual = (*ot)["visual"].as_table()) {
                    if (visual->contains("mesh")) {
                        Asset::AssetId meshId{};
                        auto r = ResolveTableField(*visual, "mesh", resolve, ".jetmesh", &meshId);
                        if (!r)
                            return r;
                        inferredDeps.push_back(meshId);
                    }
                    if (visual->contains("material")) {
                        Asset::AssetId matId{};
                        auto r = ResolveTableField(*visual, "material", resolve, ".jetmat", &matId);
                        if (!r)
                            return r;
                        inferredDeps.push_back(matId);
                    }
                }

                // v3/v4/v5 components (jet.mesh, jet.skyLight)
                if (auto* comps = (*ot)["components"].as_array()) {
                    for (auto& compNode : *comps) {
                        auto* ct = compNode.as_table();
                        if (!ct)
                            continue;
                        const auto compType = (*ct)["type"].value<std::string>().value_or("");
                        auto* data = (*ct)["data"].as_table();
                        if (!data)
                            continue;
                        if (compType == "jet.mesh") {
                            if (data->contains("mesh")) {
                                Asset::AssetId meshId{};
                                auto r =
                                    ResolveTableField(*data, "mesh", resolve, ".jetmesh", &meshId);
                                if (!r)
                                    return r;
                                inferredDeps.push_back(meshId);
                            }
                            if (data->contains("material")) {
                                Asset::AssetId matId{};
                                auto r = ResolveTableField(*data, "material", resolve, ".jetmat",
                                                           &matId);
                                if (!r)
                                    return r;
                                inferredDeps.push_back(matId);
                            }
                            if (auto* mats = (*data)["materials"].as_table()) {
                                auto r = ResolveMaterialsTable(*mats, resolve, &inferredDeps,
                                                               "components.data.materials");
                                if (!r)
                                    return r;
                            }
                        } else if (compType == "jet.skyLight") {
                            if (data->contains("environment")) {
                                Asset::AssetId envId{};
                                auto r = ResolveTableField(*data, "environment", resolve, ".jetenv",
                                                           &envId);
                                if (!r)
                                    return r;
                                inferredDeps.push_back(envId);
                            }
                        }
                    }
                }

                // v4+ model attachment & nodeOverrides
                if (version && *version >= 4) {
                    if (auto* m = (*ot)["model"].as_table()) {
                        Asset::AssetId modelId{};
                        auto r = ResolveTableField(*m, "asset", resolve, ".jetmodel", &modelId);
                        if (!r)
                            return r;
                        inferredModels.push_back(modelId);

                        if (auto* ovs = (*m)["nodeOverrides"].as_array()) {
                            for (auto& ovNode : *ovs) {
                                auto* ovt = ovNode.as_table();
                                if (!ovt)
                                    continue;
                                if (auto* mats = (*ovt)["materials"].as_table()) {
                                    auto mr = ResolveMaterialsTable(
                                        *mats, resolve, nullptr, "model.nodeOverrides.materials");
                                    if (!mr)
                                        return mr;
                                }
                            }
                        }
                    }
                }
            }
        }

        // Merge inferred technical dependencies into resolvedDeps (deduplicated, <= 64)
        for (const auto& depId : inferredDeps) {
            if (depSet.insert(depId.bytes).second) {
                resolvedDeps.push_back(depId);
            }
        }
        if (resolvedDeps.size() > 64) {
            return DocumentError("Level direct dependency cap >64",
                                 Core::RuntimeResultCode::CapacityExceeded);
        }
        toml::array depUuidArr;
        for (const auto& id : resolvedDeps) {
            depUuidArr.push_back(Asset::ToString(id));
        }
        table.insert_or_assign("dependencies", std::move(depUuidArr));

        // Merge inferred preparedModels for v4+ (deduplicated, <= 64)
        if (version && *version >= 4) {
            for (const auto& mid : inferredModels) {
                if (preparedModelSet.insert(mid.bytes).second) {
                    resolvedPreparedModels.push_back(mid);
                }
            }
            if (resolvedPreparedModels.size() > 64) {
                return DocumentError("Level v4 preparedModels cap >64",
                                     Core::RuntimeResultCode::CapacityExceeded);
            }
            if (!resolvedPreparedModels.empty() || table.contains("preparedModels")) {
                toml::array pmUuidArr;
                for (const auto& id : resolvedPreparedModels) {
                    pmUuidArr.push_back(Asset::ToString(id));
                }
                table.insert_or_assign("preparedModels", std::move(pmUuidArr));
            }
        }
    }

    if (!Encode(table, next.body)) {
        return DocumentError("Source custom value type/UTF-8/size/depth");
    }
    WorldValue value;
    auto result = DecodeWorldValue({next.body.data(), next.body.size()}, value);
    if (!result)
        return result;
    if (kind == Asset::AssetKind::WorldDocument) {
        WorldDocument doc;
        result = DecodeWorldDocument(value, doc);
    } else if (kind == Asset::AssetKind::LevelDocument) {
        LevelDocument doc;
        result = DecodeLevelDocument(value, doc);
    } else {
        auto storage = std::make_unique<ModelDecodedStorage>();
        ModelDocument doc;
        result = DecodeModelDocumentStorage(value, *storage, doc);
    }
    if (!result)
        return result;
    out = std::move(next);
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::SceneFramework::Host
