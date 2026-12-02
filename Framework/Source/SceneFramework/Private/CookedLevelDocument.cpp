#include "DocumentValidation.h"
#include "EntityTransform.h"
#include "ViewMatrices.h"
#include <cmath>
namespace JetEngine::SceneFramework {
namespace {
Core::RuntimeResult Placement(WorldValue t, Math::Transform& out) {
    auto r = Detail::DecodePlacement(t, out, false);
    if (!r)
        return r;
    const auto matrix = World::ToWorldMatrix(out);
    for (int c = 0; c < 4; ++c)
        for (int r0 = 0; r0 < 4; ++r0)
            if (!std::isfinite(static_cast<float>(matrix.Elem(c, r0))))
                return DocumentError("Derived transform finite");
    return Core::RuntimeResult::Success();
}
bool AddUniqueAsset(std::array<Asset::AssetId, 64>& arr, std::uint32_t& count, Asset::AssetId id,
                    bool& duplicate) noexcept {
    duplicate = false;
    for (std::uint32_t i = 0; i < count; ++i) {
        if (arr[i] == id) {
            duplicate = true;
            return true;
        }
    }
    if (count >= 64)
        return false;
    arr[count++] = id;
    return true;
}
}
Core::RuntimeResult DecodeLevelNodeOverride(WorldValue v, LevelNodeOverride& out) {
    using namespace Detail;
    if (!Fields(v, {"node"}, {"transform", "visible", "materials"}))
        return DocumentError("Model nodeOverride fields");
    std::string_view nodeText;
    if (!Text(v.Get("node"), nodeText, 64) || !Key(nodeText))
        return DocumentError("Model nodeOverride key");
    LevelNodeOverride next{};
    if (!TryMakeModelNodeName(nodeText, next.node))
        return DocumentError("Model nodeOverride ASCII key");
    const std::string nodePrefix = "Model nodeOverride (" + std::string(next.node.View()) + "): ";
    if (auto t = v.Get("transform")) {
        auto r = DecodePlacement(t, next.transform, true);
        if (!r)
            return DocumentError(nodePrefix + r.Message().substr(0, 96), r.Code());
        const auto matrix = World::ToWorldMatrix(next.transform);
        for (int c = 0; c < 4; ++c)
            for (int r0 = 0; r0 < 4; ++r0)
                if (!std::isfinite(static_cast<float>(matrix.Elem(c, r0))))
                    return DocumentError(nodePrefix + "override transform finite");
        next.hasTransform = true;
    }
    if (auto vis = v.Get("visible")) {
        if (!vis.Boolean(next.visible))
            return DocumentError(nodePrefix + "visible boolean");
        next.hasVisible = true;
    }
    if (auto mats = v.Get("materials")) {
        if (mats.Kind() != WorldValueKind::Table)
            return DocumentError(nodePrefix + "materials table");
        if (mats.Size() > Asset::kMaxMeshSlots)
            return DocumentError(nodePrefix + "material slot cap",
                                 Core::RuntimeResultCode::CapacityExceeded);
        for (std::uint32_t i = 0; i < mats.Size(); ++i) {
            ModelSlotOverride entry{};
            if (!Asset::TryMakeMeshSlotKey(mats.Key(i), entry.slotKey))
                return DocumentError(nodePrefix + "slot key invalid");
            for (std::uint32_t p = 0; p < next.materialCount; ++p)
                if (next.materials[p].slotKey == entry.slotKey)
                    return DocumentError(nodePrefix + "duplicate slot " +
                                         std::string(entry.slotKey.View()));
            if (!Id(mats.At(i), entry.material))
                return DocumentError(nodePrefix + "slot " + std::string(entry.slotKey.View()) +
                                     " material UUID");
            next.materials[next.materialCount++] = entry;
        }
    }
    out = next;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult DecodeLevelComponent(WorldValue v, LevelComponent& out) {
    using namespace Detail;
    LevelComponent next;
    std::int64_t version = 0;
    if (!Fields(v, {"key", "type", "dataVersion", "data"}, {"updateEnabled", "scene"}) ||
        !Text(v.Get("key"), next.key, 64) || !Key(next.key) ||
        !Text(v.Get("type"), next.type, 96) || !Key(next.type, true) ||
        !v.Get("dataVersion").Integer(version) || version <= 0 || version > UINT32_MAX)
        return DocumentError("Component key/type/dataVersion");
    next.dataVersion = static_cast<std::uint32_t>(version);
    next.data = v.Get("data");
    if (next.data.Kind() != WorldValueKind::Table || next.data.Bytes().size > 16 * 1024 ||
        !CustomDepth(next.data))
        return DocumentError("Component data table/size/depth");
    if (auto flag = v.Get("updateEnabled"))
        if (!flag.Boolean(next.updateEnabled))
            return DocumentError("Component updateEnabled");
    if (auto scene = v.Get("scene")) {
        next.hasScene = true;
        if (!Fields(scene, {}, {"parent", "transform"}))
            return DocumentError("Component scene fields");
        if (auto parent = scene.Get("parent"))
            if (!Text(parent, next.parent, 64) || (next.parent != "@root" && !Key(next.parent)))
                return DocumentError("Component parent key");
        if (auto t = scene.Get("transform")) {
            auto r = Placement(t, next.local);
            if (!r)
                return r;
        }
    }
    out = next;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult DecodeLevelObject(WorldValue v, LevelObject& out,
                                      std::uint32_t semanticVersion) {
    if (semanticVersion < 1 || semanticVersion > 5)
        return DocumentError("Unsupported object schema", Core::RuntimeResultCode::Unsupported);
    using namespace Detail;
    LevelObject next;
    std::int64_t version = 0;
    if (semanticVersion >= 4 && v.Get("model") && v.Get("visual"))
        return DocumentError("Level v4 object cannot mix model and legacy visual");
    const auto opt =
        semanticVersion >= 4
            ? std::initializer_list<std::string_view>{"components", "model"}
            : (semanticVersion == 3 ? std::initializer_list<std::string_view>{"components"}
                                    : std::initializer_list<std::string_view>{"visual"});
    if (!Fields(
            v,
            {"id", "type", "dataVersion", "name", "transform", "updateEnabled", "visible", "data"},
            opt) ||
        !Id(v.Get("id"), next.localId) || !Text(v.Get("type"), next.type, 96) ||
        !Key(next.type, true) || !v.Get("dataVersion").Integer(version) || version <= 0 ||
        version > UINT32_MAX || !Text(v.Get("name"), next.name, 128) ||
        !v.Get("updateEnabled").Boolean(next.spawn.updateEnabled) ||
        !v.Get("visible").Boolean(next.spawn.visible))
        return DocumentError("Level object id/type/dataVersion/name/flags");
    next.dataVersion = static_cast<std::uint32_t>(version);
    next.data = v.Get("data");
    if (next.data.Kind() != WorldValueKind::Table || next.data.Bytes().size > 16 * 1024 ||
        !CustomDepth(next.data))
        return DocumentError("Level object data table/size/depth");
    auto placement = Placement(v.Get("transform"), next.spawn.transform);
    if (!placement)
        return placement;
    next.components = v.Get("components");
    if (next.components) {
        if (next.components.Kind() != WorldValueKind::Array || next.components.Size() > 63)
            return DocumentError("Owner component array/cap",
                                 Core::RuntimeResultCode::CapacityExceeded);
        std::array<LevelComponent, 63> components{};
        const auto n = next.components.Size();
        for (unsigned i = 0; i < n; ++i) {
            auto r = DecodeLevelComponent(next.components.At(i), components[i]);
            if (!r)
                return r;
            for (unsigned j = 0; j < i; ++j)
                if (components[i].key == components[j].key)
                    return DocumentError("Duplicate component key");
        }
        const bool deferExternalModelParent = v.Get("model").Kind() != WorldValueKind::Invalid;
        for (unsigned i = 0; i < n; ++i) {
            auto parent = components[i].parent;
            unsigned depth = 0;
            while (parent != "@root") {
                unsigned j = 0;
                for (; j < n && components[j].key != parent; ++j) {
                }
                if (j == n) {
                    if (deferExternalModelParent)
                        break;
                    return DocumentError("Dangling/cyclic component parent");
                }
                if (++depth > n)
                    return DocumentError("Dangling/cyclic component parent");
                parent = components[j].parent;
            }
        }
    }
    if (auto modelVal = v.Get("model")) {
        if (!Fields(modelVal, {"asset"}, {"nodeOverrides"}) ||
            !Id(modelVal.Get("asset"), next.modelAsset))
            return DocumentError("Level v4 object model table/asset invalid");
        next.hasModel = true;
        if (auto ovVal = modelVal.Get("nodeOverrides")) {
            if (ovVal.Kind() != WorldValueKind::Array)
                return DocumentError("Level v4 nodeOverrides must be an array");
            if (ovVal.Size() > 63)
                return DocumentError("Level v4 nodeOverrides cap exceeded",
                                     Core::RuntimeResultCode::CapacityExceeded);
            std::array<ModelNodeName, 63> seenNodes{};
            for (std::uint32_t i = 0; i < ovVal.Size(); ++i) {
                LevelNodeOverride parsedOv{};
                auto r = DecodeLevelNodeOverride(ovVal.At(i), parsedOv);
                if (!r)
                    return r;
                for (std::uint32_t j = 0; j < i; ++j)
                    if (seenNodes[j] == parsedOv.node)
                        return DocumentError("Duplicate node in model nodeOverrides");
                seenNodes[i] = parsedOv.node;
            }
            next.nodeOverrides = ovVal;
        }
    }
    if (auto visual = v.Get("visual"))
        if (!Fields(visual, {"mesh", "material"}) ||
            !Id(visual.Get("mesh"), next.spawn.visual.mesh) ||
            !Id(visual.Get("material"), next.spawn.visual.material))
            return DocumentError("Level object visual mesh/material");
    out = next;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult DecodeLevelDocument(WorldValue value, LevelDocument& out) {
    using namespace Detail;
    std::int64_t schema = 0;
    if (value.Get("version").Integer(schema) && (schema < 1 || schema > 5))
        return DocumentError("Level unsupported schema version " + std::to_string(schema),
                             Core::RuntimeResultCode::Unsupported);
    LevelDocument next;
    std::string_view format, name;
    const auto opt =
        schema >= 4
            ? std::initializer_list<std::string_view>{"initialStreamingLevels", "viewpoint",
                                                      "preparedModels", "runtimeMaterials"}
            : std::initializer_list<std::string_view>{"initialStreamingLevels", "viewpoint"};
    const bool fields =
        schema >= 2 ? Fields(value, {"format", "version", "name", "dependencies", "objects"}, opt)
                    : Fields(value, {"format", "version", "name", "dependencies", "objects"});
    if (!fields || !value.Get("format").String(format) || format != "jetlevel" ||
        (schema < 1 || schema > 5) || !Text(value.Get("name"), name, 128) ||
        value.Get("dependencies").Kind() != WorldValueKind::Array ||
        value.Get("objects").Kind() != WorldValueKind::Array)
        return DocumentError("Level root format/version/name/dependencies/objects");
    next.semanticVersion = static_cast<std::uint32_t>(schema);
    if (auto initial = value.Get("initialStreamingLevels")) {
        if (initial.Kind() != WorldValueKind::Array)
            return DocumentError("Level initialStreamingLevels array");
        if (initial.Size() > 3)
            return DocumentError("Level <=3 initial streams",
                                 Core::RuntimeResultCode::CapacityExceeded);
        for (std::uint32_t i = 0; i < initial.Size(); ++i) {
            auto& id = next.initialStreamingLevels[i];
            if (!Id(initial.At(i), id))
                return DocumentError("Level initial stream UUID");
            for (std::uint32_t j = 0; j < i; ++j)
                if (id == next.initialStreamingLevels[j])
                    return DocumentError("Level duplicate initial stream");
            ++next.initialStreamingCount;
        }
    }
    if (auto pm = value.Get("preparedModels")) {
        if (pm.Kind() != WorldValueKind::Array)
            return DocumentError("Level v4 preparedModels must be an array");
        if (pm.Size() > 64)
            return DocumentError("Level v4 preparedModels cap exceeded",
                                 Core::RuntimeResultCode::CapacityExceeded);
        for (std::uint32_t i = 0; i < pm.Size(); ++i) {
            Asset::AssetId id{};
            if (!Id(pm.At(i), id))
                return DocumentError("Level v4 preparedModels UUID");
            bool dup = false;
            if (!AddUniqueAsset(next.preparedModels, next.preparedModelCount, id, dup) || dup)
                return DocumentError("Level v4 duplicate preparedModel");
        }
    }
    if (auto rm = value.Get("runtimeMaterials")) {
        if (rm.Kind() != WorldValueKind::Array)
            return DocumentError("Level v4 runtimeMaterials must be an array");
        if (rm.Size() > 64)
            return DocumentError("Level v4 runtimeMaterials cap exceeded",
                                 Core::RuntimeResultCode::CapacityExceeded);
        for (std::uint32_t i = 0; i < rm.Size(); ++i) {
            Asset::AssetId id{};
            if (!Id(rm.At(i), id))
                return DocumentError("Level v4 runtimeMaterials UUID");
            bool dup = false;
            if (!AddUniqueAsset(next.runtimeMaterials, next.runtimeMaterialCount, id, dup) || dup)
                return DocumentError("Level v4 duplicate runtimeMaterial");
        }
    }
    next.nameBytes = static_cast<std::uint32_t>(name.size());
    std::memcpy(next.name.data(), name.data(), name.size());
    auto deps = value.Get("dependencies");
    if (deps.Size() > 64)
        return DocumentError("Level dependency cap", Core::RuntimeResultCode::CapacityExceeded);
    for (std::uint32_t i = 0; i < deps.Size(); ++i) {
        Asset::AssetId id;
        if (!Id(deps.At(i), id))
            return DocumentError("Level dependency UUID");
        auto before = next.dependencyCount;
        if (!AddDependency(next, id) || before == next.dependencyCount)
            return DocumentError("Level duplicate dependency");
    }
    bool dummyDup = false;
    for (std::uint32_t i = 0; i < next.dependencyCount; ++i) {
        if (!AddUniqueAsset(next.packageDeps, next.packageDepCount, next.dependencies[i], dummyDup))
            return DocumentError("Level package dep cap",
                                 Core::RuntimeResultCode::CapacityExceeded);
        if (!AddUniqueAsset(next.effectivePopulationDemands, next.effectivePopulationDemandCount,
                            next.dependencies[i], dummyDup))
            return DocumentError("Level effective demand cap",
                                 Core::RuntimeResultCode::CapacityExceeded);
    }
    next.objects = value.Get("objects");
    if (next.objects.Size() > 2048)
        return DocumentError("Level aggregate object cap",
                             Core::RuntimeResultCode::CapacityExceeded);
    std::array<Asset::AssetId, 2048> ids{};
    std::size_t encoded = 0;
    std::uint32_t componentCount = next.objects.Size();
    for (std::uint32_t i = 0; i < next.objects.Size(); ++i) {
        LevelObject object;
        auto result = DecodeLevelObject(next.objects.At(i), object, next.semanticVersion);
        if (!result)
            return result;
        for (std::uint32_t j = 0; j < i; ++j)
            if (ids[j] == object.localId)
                return DocumentError("Level duplicate local object UUID");
        ids[i] = object.localId;
        encoded += object.data.Bytes().size;
        if (encoded > 512 * 1024)
            return DocumentError("Level aggregate data cap",
                                 Core::RuntimeResultCode::CapacityExceeded);
        if (object.spawn.visual.mesh.IsValid()) {
            if (!AddDependency(next, object.spawn.visual.mesh) ||
                !AddDependency(next, object.spawn.visual.material))
                return DocumentError("Level inferred dependency cap",
                                     Core::RuntimeResultCode::CapacityExceeded);
            if (!AddUniqueAsset(next.packageDeps, next.packageDepCount, object.spawn.visual.mesh,
                                dummyDup) ||
                !AddUniqueAsset(next.packageDeps, next.packageDepCount,
                                object.spawn.visual.material, dummyDup))
                return DocumentError("Level package dep cap",
                                     Core::RuntimeResultCode::CapacityExceeded);
            if (!AddUniqueAsset(next.effectivePopulationDemands,
                                next.effectivePopulationDemandCount, object.spawn.visual.mesh,
                                dummyDup) ||
                !AddUniqueAsset(next.effectivePopulationDemands,
                                next.effectivePopulationDemandCount, object.spawn.visual.material,
                                dummyDup))
                return DocumentError("Level effective demand cap",
                                     Core::RuntimeResultCode::CapacityExceeded);
        }
        if (object.hasModel) {
            if (!AddUniqueAsset(next.packageDeps, next.packageDepCount, object.modelAsset,
                                dummyDup))
                return DocumentError("Level v4 package dep cap",
                                     Core::RuntimeResultCode::CapacityExceeded);
            if (!AddUniqueAsset(next.effectivePopulationDemands,
                                next.effectivePopulationDemandCount, object.modelAsset, dummyDup))
                return DocumentError("Level v4 demand cap",
                                     Core::RuntimeResultCode::CapacityExceeded);
            if (object.nodeOverrides) {
                for (std::uint32_t r = 0; r < object.nodeOverrides.Size(); ++r) {
                    LevelNodeOverride ov{};
                    auto dr = DecodeLevelNodeOverride(object.nodeOverrides.At(r), ov);
                    if (!dr)
                        return dr;
                    for (std::uint32_t m = 0; m < ov.materialCount; ++m) {
                        if (!AddUniqueAsset(next.packageDeps, next.packageDepCount,
                                            ov.materials[m].material, dummyDup))
                            return DocumentError("Level v4 override dep cap",
                                                 Core::RuntimeResultCode::CapacityExceeded);
                        if (!AddUniqueAsset(next.effectivePopulationDemands,
                                            next.effectivePopulationDemandCount,
                                            ov.materials[m].material, dummyDup))
                            return DocumentError("Level v4 override demand cap",
                                                 Core::RuntimeResultCode::CapacityExceeded);
                    }
                }
            }
        }
        componentCount += object.components.Size();
        if (componentCount > 8192)
            return DocumentError("Level component cap", Core::RuntimeResultCode::CapacityExceeded);
        for (unsigned j = 0; j < object.components.Size(); ++j) {
            LevelComponent c;
            result = DecodeLevelComponent(object.components.At(j), c);
            if (!result)
                return result;
            encoded += c.data.Bytes().size;
            if (encoded > 512 * 1024)
                return DocumentError("Level aggregate data cap",
                                     Core::RuntimeResultCode::CapacityExceeded);
        }
    }
    if (schema >= 4) {
        for (std::uint32_t i = 0; i < next.preparedModelCount; ++i) {
            if (!AddUniqueAsset(next.packageDeps, next.packageDepCount, next.preparedModels[i],
                                dummyDup))
                return DocumentError("Level v4 preparedModels dep cap",
                                     Core::RuntimeResultCode::CapacityExceeded);
            if (!AddUniqueAsset(next.effectivePopulationDemands,
                                next.effectivePopulationDemandCount, next.preparedModels[i],
                                dummyDup))
                return DocumentError("Level v4 preparedModels demand cap",
                                     Core::RuntimeResultCode::CapacityExceeded);
        }
        for (std::uint32_t i = 0; i < next.runtimeMaterialCount; ++i) {
            if (!AddUniqueAsset(next.packageDeps, next.packageDepCount, next.runtimeMaterials[i],
                                dummyDup))
                return DocumentError("Level v4 runtimeMaterials dep cap",
                                     Core::RuntimeResultCode::CapacityExceeded);
        }
    }
    if (auto viewpoint = value.Get("viewpoint")) {
        auto& vp = next.viewpoint;
        if (schema >= 3) {
            if (!Fields(viewpoint, {"object", "component"}) ||
                !Id(viewpoint.Get("object"), vp.object) ||
                !Text(viewpoint.Get("component"), vp.component, 64) || !Key(vp.component))
                return DocumentError("Level component viewpoint fields");
            bool found = false;
            for (unsigned i = 0; i < next.objects.Size(); ++i) {
                LevelObject object;
                auto r = DecodeLevelObject(next.objects.At(i), object,
                                           static_cast<std::uint32_t>(schema));
                if (!r)
                    return r;
                if (object.localId == vp.object)
                    for (unsigned j = 0; j < object.components.Size(); ++j) {
                        LevelComponent c;
                        r = DecodeLevelComponent(object.components.At(j), c);
                        if (!r)
                            return r;
                        if (c.key == vp.component)
                            found = true;
                    }
            }
            if (!found)
                return DocumentError("Level viewpoint must name declared component");
            vp.present = true;
        } else {
            if (!Fields(viewpoint, {"object", "verticalFovRadians", "nearPlane", "farPlane"},
                        {"exposureEv100"}) ||
                !Id(viewpoint.Get("object"), vp.object) ||
                !Float(viewpoint.Get("verticalFovRadians"), vp.verticalFovRadians) ||
                !Float(viewpoint.Get("nearPlane"), vp.nearPlane) ||
                !Float(viewpoint.Get("farPlane"), vp.farPlane))
                return DocumentError("Level local viewpoint fields");
            if (auto ev = viewpoint.Get("exposureEv100")) {
                if (!Float(ev, vp.exposureEv100))
                    return DocumentError("Level local viewpoint exposureEv100");
            }
            auto projection = Math::Mat4::Identity();
            if (!RenderCore::TryMakePerspective(vp.verticalFovRadians, 1, vp.nearPlane, vp.farPlane,
                                                projection))
                return DocumentError("Level viewpoint projection");
            bool found = false;
            for (std::uint32_t i = 0; i < next.objects.Size(); ++i) {
                LevelObject object;
                auto r = DecodeLevelObject(next.objects.At(i), object);
                if (!r)
                    return r;
                if (object.localId == vp.object) {
                    auto inverse = Math::Mat4::Identity();
                    if (!RenderCore::TryMakeViewFromWorld(
                            World::ToWorldMatrix(object.spawn.transform), inverse))
                        return DocumentError("Level viewpoint placement invertible");
                    found = true;
                }
            }
            if (!found)
                return DocumentError("Level viewpoint local UUID missing");
            vp.present = true;
        }
    }
    for (std::uint32_t i = 0; i < next.initialStreamingCount; ++i)
        for (std::uint32_t j = 0; j < next.packageDepCount; ++j)
            if (next.initialStreamingLevels[i] == next.packageDeps[j])
                return DocumentError(
                    "Level opening reference is not a package dependency conflict");
    if (next.packageDepCount + next.initialStreamingCount > 64)
        return DocumentError("Level direct dependency cap",
                             Core::RuntimeResultCode::CapacityExceeded);
    std::sort(next.dependencies.begin(), next.dependencies.begin() + next.dependencyCount,
              [](auto a, auto b) { return a.bytes < b.bytes; });
    std::sort(next.packageDeps.begin(), next.packageDeps.begin() + next.packageDepCount,
              [](auto a, auto b) { return a.bytes < b.bytes; });
    std::sort(next.effectivePopulationDemands.begin(),
              next.effectivePopulationDemands.begin() + next.effectivePopulationDemandCount,
              [](auto a, auto b) { return a.bytes < b.bytes; });
    out = next;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult Detail::ExactDependencies(const Asset::CookedPayloadView& payload,
                                              const Asset::ProjectContentDesc& catalog,
                                              const Asset::AssetId* ids, std::size_t count,
                                              Asset::AssetKind kind, bool includeOpening) {
    if (!catalog.ValidCatalog())
        return DocumentError("Invalid counted catalog");
    auto chunk = payload.chunks[1];
    if (chunk.count != count)
        return DocumentError("DEPS exact direct set size");
    std::array<Asset::AssetId, 64> sorted{};
    std::copy_n(ids, count, sorted.begin());
    std::sort(sorted.begin(), sorted.begin() + count,
              [](auto a, auto b) { return a.bytes < b.bytes; });
    for (std::size_t i = 0; i < count; ++i) {
        auto ptr = payload.bytes.data + chunk.offset + i * 48;
        Asset::AssetId id;
        Asset::ContentKey key;
        std::copy_n(ptr, 16, id.bytes.begin());
        std::copy_n(ptr + 16, 32, key.bytes.begin());
        if (id != sorted[i])
            return DocumentError("DEPS exact direct AssetId");
        bool found = false;
        for (const auto& file : catalog.Files())
            if (file.payload.id == id) {
                const auto k = static_cast<unsigned>(file.payload.kind);
                if (file.payload.key != key ||
                    (kind == Asset::AssetKind::LevelDocument
                         ? file.payload.kind != kind
                         : !(k >= 1 && (k <= 3 || (includeOpening && k == 5) || k == 6 || k == 7))))
                    return DocumentError("DEPS catalog kind/key");
                found = true;
                break;
            }
        if (!found)
            return DocumentError("DEPS missing catalog AssetId");
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult DecodeCookedLevel(const Asset::CookedPayloadView& candidate,
                                      const Asset::ProjectContentDesc& catalog,
                                      LevelDocument& out) {
    Asset::CookedPayloadView payload;
    auto verified = Detail::CheckedPayload(candidate, Asset::AssetKind::LevelDocument, payload);
    if (!verified)
        return verified;
    if (payload.descriptor.kind != Asset::AssetKind::LevelDocument || payload.chunkCount != 2)
        return DocumentError("Level envelope kind/chunks");
    auto c = payload.chunks[0];
    WorldValue value;
    auto result = DecodeWorldValue(
        {payload.bytes.data + c.offset, static_cast<std::size_t>(c.length)}, value);
    if (!result)
        return result;
    LevelDocument next;
    result = DecodeLevelDocument(value, next);
    if (!result)
        return result;
    std::array<Asset::AssetId, 64> direct =
        next.semanticVersion >= 4 ? next.packageDeps : next.dependencies;
    auto count = next.semanticVersion >= 4 ? next.packageDepCount : next.dependencyCount;
    for (std::uint32_t i = 0; i < next.initialStreamingCount; ++i) {
        if (next.initialStreamingLevels[i] == payload.descriptor.id)
            return DocumentError("Level self reference");
        direct[count++] = next.initialStreamingLevels[i];
    }
    auto inSet = [](const std::array<Asset::AssetId, 64>& s, std::uint32_t n, Asset::AssetId id) {
        for (std::uint32_t k = 0; k < n; ++k)
            if (s[k] == id)
                return true;
        return false;
    };
    // Validate the semantic sets independently before the exact union check.
    for (std::uint32_t i = 0; i < count; ++i) {
        bool found = false;
        const auto depId = direct[i];
        bool isOpening = false;
        for (std::uint32_t s = 0; s < next.initialStreamingCount; ++s)
            if (next.initialStreamingLevels[s] == depId)
                isOpening = true;
        bool isModel = inSet(next.preparedModels, next.preparedModelCount, depId);
        if (!isModel && next.semanticVersion >= 4)
            for (std::uint32_t o = 0; o < next.objects.Size(); ++o) {
                LevelObject obj;
                if (DecodeLevelObject(next.objects.At(o), obj, next.semanticVersion) &&
                    obj.hasModel && obj.modelAsset == depId) {
                    isModel = true;
                    break;
                }
            }
        bool isTech = inSet(next.dependencies, next.dependencyCount, depId);
        for (const auto& file : catalog.Files())
            if (file.payload.id == depId) {
                auto kind = file.payload.kind;
                if (isOpening)
                    found = (kind == Asset::AssetKind::LevelDocument);
                else if (isModel)
                    found = (kind == Asset::AssetKind::ModelDocument);
                else if (isTech)
                    found = (static_cast<unsigned>(kind) >= 1 && static_cast<unsigned>(kind) <= 3) ||
                            kind == Asset::AssetKind::Environment;
                else
                    found = (kind == Asset::AssetKind::Material);
                break;
            }
        if (!found)
            return DocumentError("Level dependency catalog kind");
    }
    result = Detail::ExactDependencies(payload, catalog, direct.data(), count,
                                       Asset::AssetKind::Mesh, true);
    if (result)
        out = next;
    return result;
}
}
