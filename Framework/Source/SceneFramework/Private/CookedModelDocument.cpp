#include "ModelDocument.h"
#include "DocumentValidation.h"
#include "PlanDecodeContext.h"
#include "EntityTransform.h"
#include <algorithm>
#include <array>
#include <cstring>

namespace JetEngine::SceneFramework {
namespace {

Core::RuntimeResult
ModelNodeError(std::uint32_t nodeIndex, std::string_view nodeKey, std::string_view detail,
               Core::RuntimeResultCode code = Core::RuntimeResultCode::DataInvalid,
               std::string_view slotKey = {}) {
    std::string msg = "Model node #" + std::to_string(nodeIndex);
    if (!nodeKey.empty()) {
        msg += " (";
        msg.append(nodeKey.substr(0, std::min<std::size_t>(nodeKey.size(), 32)));
        msg += ')';
    }
    if (!slotKey.empty()) {
        msg += " slot ";
        msg.append(slotKey.substr(0, std::min<std::size_t>(slotKey.size(), 32)));
    }
    msg += ": ";
    msg.append(detail.substr(0, std::min<std::size_t>(detail.size(), 96)));
    return DocumentError(msg, code);
}

bool AddModelDep(std::array<ModelDependencyDesc, kMaxModelDependencies>& deps, std::uint32_t& count,
                 Asset::AssetId id, Asset::AssetKind kind) noexcept {
    for (std::uint32_t i = 0; i < count; ++i) {
        if (deps[i].id == id) {
            return deps[i].kind == kind;
        }
    }
    if (count >= kMaxModelDependencies)
        return false;
    deps[count++] = ModelDependencyDesc{id, kind};
    return true;
}

template <class T>
Core::RuntimeResult CopyToPlan(PlanDecodeContext& context, const T* src, std::uint32_t count,
                               const T*& outPtr) {
    if (!count) {
        outPtr = nullptr;
        return Core::RuntimeResult::Success();
    }
    void* raw = nullptr;
    auto r = context.Allocate(sizeof(T) * std::size_t(count), alignof(T), raw);
    if (!r)
        return r;
    auto* dst = new (raw) T[count]{};
    for (std::uint32_t i = 0; i < count; ++i)
        dst[i] = src[i];
    outPtr = dst;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult VerifyDepsChunk(const Asset::CookedPayloadView& payload,
                                    const ModelDependencyDesc* deps, std::uint32_t count,
                                    const Asset::ProjectContentDesc* catalog, ModelNodeDesc* nodes,
                                    std::uint32_t nodeCount) {
    const auto& chunk = payload.chunks[1];
    if (chunk.tag != Asset::kChunkTagDeps || chunk.count != count) {
        return DocumentError("Model DEPS exact direct set size (" +
                             Asset::ToString(payload.descriptor.id) + ")");
    }
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto* row = payload.bytes.data + chunk.offset + std::size_t(i) * 48;
        Asset::AssetId rowId{};
        Asset::ContentKey rowKey{};
        std::copy_n(row, 16, rowId.bytes.begin());
        std::copy_n(row + 16, 32, rowKey.bytes.begin());
        const auto prefix =
            "Model DEPS #" + std::to_string(i) + " (" + Asset::ToString(rowId) + "): ";
        if (rowId != deps[i].id)
            return DocumentError(prefix + "order/identity mismatch");
        if (catalog) {
            bool matched = false;
            for (const auto& f : catalog->Files()) {
                if (f.payload.id == rowId) {
                    if (f.payload.key != rowKey || f.payload.kind != deps[i].kind) {
                        return DocumentError(prefix + "catalog key/kind mismatch");
                    }
                    matched = true;
                    break;
                }
            }
            if (!matched)
                return DocumentError(prefix + "missing from catalog");
            if (deps[i].kind == Asset::AssetKind::Mesh) {
                for (std::uint32_t n = 0; n < nodeCount; ++n) {
                    if (nodes[n].isMesh && nodes[n].mesh == rowId) {
                        nodes[n].meshKey = rowKey;
                    }
                }
            }
        }
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ParseModelBody(
    WorldValue value, std::array<ModelNodeDesc, kMaxModelNodes - 1>& outNodes,
    std::uint32_t& outNodeCount,
    std::array<ModelSlotOverride, (kMaxModelNodes - 1) * Asset::kMaxMeshSlots>& outOverrides,
    std::uint32_t& outOverrideCount,
    std::array<ModelDependencyDesc, kMaxModelDependencies>& outDeps, std::uint32_t& outDepCount,
    ModelDocumentName& outName) {
    using namespace Detail;
    if (!Fields(value, {"format", "version", "name", "nodes"})) {
        return DocumentError("Model root requires format/version/name/nodes");
    }
    std::string_view format, docName;
    std::int64_t version = 0;
    if (!value.Get("format").String(format) || format != "jetmodel") {
        return DocumentError("Model format must equal 'jetmodel'");
    }
    if (!value.Get("version").Integer(version) || version != kModelDocumentVersion) {
        return DocumentError("Unsupported model semantic version",
                             Core::RuntimeResultCode::Unsupported);
    }
    if (!Text(value.Get("name"), docName, kMaxModelDocNameBytes) || !ValidUtf8(docName)) {
        return DocumentError("Model name must be 1..128 UTF-8 bytes");
    }
    for (char c : docName) {
        if (c == '\0')
            return DocumentError("Model name contains NUL");
    }
    outName = {};
    outName.length = static_cast<std::uint8_t>(docName.size());
    std::memcpy(outName.bytes.data(), docName.data(), docName.size());

    auto nodesVal = value.Get("nodes");
    if (nodesVal.Kind() != WorldValueKind::Array || nodesVal.Size() == 0) {
        return DocumentError("Model requires 1..63 nodes");
    }
    if (nodesVal.Size() > kMaxModelNodes - 1) {
        return DocumentError("Model exceeds 63 explicit nodes",
                             Core::RuntimeResultCode::CapacityExceeded);
    }

    outNodeCount = nodesVal.Size();
    outOverrideCount = 0;
    outDepCount = 0;

    for (std::uint32_t i = 0; i < outNodeCount; ++i) {
        auto nv = nodesVal.At(i);
        if (nv.Kind() != WorldValueKind::Table)
            return ModelNodeError(i, {}, "Model node must be a table");
        std::string_view keyText, kindText, parentText;
        if (!Text(nv.Get("key"), keyText, kMaxModelNodeNameBytes) || !Key(keyText)) {
            return ModelNodeError(i, {}, "Model node key invalid");
        }
        if (!nv.Get("kind").String(kindText) || (kindText != "scene" && kindText != "mesh")) {
            return ModelNodeError(i, keyText, "Model node kind must be scene or mesh");
        }
        if (!Text(nv.Get("parent"), parentText, kMaxModelNodeNameBytes)) {
            return ModelNodeError(i, keyText, "Model node parent invalid");
        }

        ModelNodeDesc node{};
        if (!TryMakeModelNodeName(keyText, node.name))
            return ModelNodeError(i, {}, "Model node key ASCII invalid");
        for (std::uint32_t prev = 0; prev < i; ++prev) {
            if (outNodes[prev].name == node.name)
                return ModelNodeError(i, keyText, "Duplicate model node key");
        }
        if (parentText == "@root") {
            node.parentIndex = kModelInvalidParentIndex;
        } else {
            if (!Key(parentText))
                return ModelNodeError(i, keyText, "Model node parent key invalid");
            std::int32_t foundParent = kModelInvalidParentIndex;
            for (std::uint32_t prev = 0; prev < i; ++prev) {
                if (outNodes[prev].name.View() == parentText) {
                    foundParent = static_cast<std::int32_t>(prev);
                    break;
                }
            }
            if (foundParent == kModelInvalidParentIndex) {
                return ModelNodeError(i, keyText,
                                      "Model node parent missing or not earlier than child");
            }
            node.parentIndex = foundParent;
        }

        auto tr = DecodePlacement(nv.Get("transform"), node.localTransform, true);
        if (!tr)
            return ModelNodeError(i, keyText, tr.Message(), tr.Code());
        const auto matrix = World::ToWorldMatrix(node.localTransform);
        for (int c = 0; c < 4; ++c) {
            for (int r0 = 0; r0 < 4; ++r0) {
                if (!std::isfinite(static_cast<float>(matrix.Elem(c, r0)))) {
                    return ModelNodeError(i, keyText, "Model node derived transform non-finite");
                }
            }
        }

        if (kindText == "scene") {
            if (!Fields(nv, {"key", "kind", "parent", "transform"})) {
                return ModelNodeError(i, keyText,
                                      "Scene node forbids mesh/material/visible/extra fields");
            }
            node.isMesh = false;
            node.visible = true;
        } else {
            if (!Fields(nv, {"key", "kind", "parent", "transform", "mesh"},
                        {"visible", "material", "materials"})) {
                return ModelNodeError(i, keyText, "Mesh node has unknown or forbidden fields");
            }
            node.isMesh = true;
            if (!Id(nv.Get("mesh"), node.mesh))
                return ModelNodeError(i, keyText, "Mesh node mesh UUID invalid");
            if (!AddModelDep(outDeps, outDepCount, node.mesh, Asset::AssetKind::Mesh)) {
                return ModelNodeError(
                    i, keyText, "Model dependency conflict or 64-entry cap exceeded",
                    outDepCount >= kMaxModelDependencies ? Core::RuntimeResultCode::CapacityExceeded
                                                         : Core::RuntimeResultCode::DataInvalid);
            }
            if (auto vis = nv.Get("visible")) {
                if (!vis.Boolean(node.visible))
                    return ModelNodeError(i, keyText, "Mesh node visible must be boolean");
            } else {
                node.visible = true;
            }
            const auto singleMat = nv.Get("material");
            const auto tableMats = nv.Get("materials");
            if (singleMat && tableMats) {
                return ModelNodeError(
                    i, keyText, "Mesh node cannot combine legacy material and sectioned materials");
            }
            node.firstOverride = outOverrideCount;
            if (singleMat) {
                Asset::AssetId matId{};
                if (!Id(singleMat, matId)) {
                    return ModelNodeError(i, keyText, "Mesh node legacy material UUID invalid",
                                          Core::RuntimeResultCode::DataInvalid, "material");
                }
                if (!AddModelDep(outDeps, outDepCount, matId, Asset::AssetKind::Material)) {
                    return ModelNodeError(
                        i, keyText, "Model material dependency conflict or 64-entry cap exceeded",
                        outDepCount >= kMaxModelDependencies
                            ? Core::RuntimeResultCode::CapacityExceeded
                            : Core::RuntimeResultCode::DataInvalid,
                        "material");
                }
                ModelSlotOverride ov{};
                if (!Asset::TryMakeMeshSlotKey("material", ov.slotKey)) {
                    return ModelNodeError(i, keyText, "Virtual slot key error",
                                          Core::RuntimeResultCode::DataInvalid, "material");
                }
                ov.material = matId;
                outOverrides[outOverrideCount++] = ov;
                node.overrideCount = 1;
                node.legacyMaterial = true;
            } else if (tableMats) {
                if (tableMats.Kind() != WorldValueKind::Table) {
                    return ModelNodeError(i, keyText, "Mesh node materials must be a table");
                }
                if (tableMats.Size() > Asset::kMaxMeshSlots) {
                    return ModelNodeError(i, keyText, "Mesh node materials exceed 32 slots",
                                          Core::RuntimeResultCode::CapacityExceeded);
                }
                for (std::uint32_t m = 0; m < tableMats.Size(); ++m) {
                    const auto slotName = tableMats.Key(m);
                    ModelSlotOverride ov{};
                    if (!Asset::TryMakeMeshSlotKey(slotName, ov.slotKey)) {
                        return ModelNodeError(i, keyText, "Section slot key invalid");
                    }
                    for (std::uint32_t prev = node.firstOverride; prev < outOverrideCount; ++prev) {
                        if (outOverrides[prev].slotKey == ov.slotKey) {
                            return ModelNodeError(i, keyText, "Duplicate node material slot key",
                                                  Core::RuntimeResultCode::DataInvalid, slotName);
                        }
                    }
                    if (!Id(tableMats.At(m), ov.material)) {
                        return ModelNodeError(i, keyText, "Sectioned slot material UUID invalid",
                                              Core::RuntimeResultCode::DataInvalid, slotName);
                    }
                    if (!AddModelDep(outDeps, outDepCount, ov.material,
                                     Asset::AssetKind::Material)) {
                        return ModelNodeError(
                            i, keyText, "Model slot material conflict or 64-entry cap exceeded",
                            outDepCount >= kMaxModelDependencies
                                ? Core::RuntimeResultCode::CapacityExceeded
                                : Core::RuntimeResultCode::DataInvalid,
                            slotName);
                    }
                    outOverrides[outOverrideCount++] = ov;
                }
                node.overrideCount = tableMats.Size();
                node.legacyMaterial = false;
            }
        }
        outNodes[i] = node;
    }

    std::sort(outDeps.begin(), outDeps.begin() + outDepCount,
              [](const ModelDependencyDesc& a, const ModelDependencyDesc& b) {
                  return a.id.bytes < b.id.bytes;
              });
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult DecodeModelCore(const Asset::CookedPayloadView& candidate,
                                    const Asset::ProjectContentDesc* catalog,
                                    ModelDecodedStorage& target, ModelDocument& next) noexcept {
    if (catalog && !catalog->ValidCatalog())
        return DocumentError("Model catalog invalid");
    Asset::CookedPayloadView payload{};
    auto vr = Detail::CheckedPayload(candidate, Asset::AssetKind::ModelDocument, payload);
    if (!vr)
        return vr;
    if (payload.chunkCount != 2 || payload.chunks[0].tag != 0x4c415644u ||
        payload.chunks[0].auxiliary != 1) {
        return DocumentError("Model envelope chunks/semantic version invalid");
    }
    WorldValue value{};
    auto dr = DecodeWorldValue({payload.bytes.data + payload.chunks[0].offset,
                                static_cast<std::size_t>(payload.chunks[0].length)},
                               value);
    if (!dr)
        return dr;

    std::uint32_t nodeCount = 0, overrideCount = 0, depCount = 0;
    ModelDocumentName name{};
    auto pr = ParseModelBody(value, target.nodes, nodeCount, target.overrides, overrideCount,
                             target.dependencies, depCount, name);
    if (!pr) {
        return DocumentError("Model " + Asset::ToString(payload.descriptor.id) + ": " +
                                 pr.Message().substr(0, 144),
                             pr.Code());
    }

    auto vr2 = VerifyDepsChunk(payload, target.dependencies.data(), depCount, catalog,
                               target.nodes.data(), nodeCount);
    if (!vr2)
        return vr2;

    next = {};
    next.version = kModelDocumentVersion;
    next.id = payload.descriptor.id;
    next.key = payload.descriptor.key;
    next.digest = payload.descriptor.digest;
    next.name = name;
    next.nodeCount = nodeCount;
    next.overrideCount = overrideCount;
    next.dependencyCount = depCount;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult DecodeModelInternal(const Asset::CookedPayloadView& candidate,
                                        const Asset::ProjectContentDesc* catalog,
                                        PlanDecodeContext& context,
                                        ModelDocument& output) noexcept {
    try {
        ModelDecodedStorage target{};
        ModelDocument next{};
        auto r = DecodeModelCore(candidate, catalog, target, next);
        if (!r)
            return r;
        if (auto cr = CopyToPlan(context, target.nodes.data(), next.nodeCount, next.nodes); !cr)
            return cr;
        if (auto cr =
                CopyToPlan(context, target.overrides.data(), next.overrideCount, next.overrides);
            !cr)
            return cr;
        if (auto cr = CopyToPlan(context, target.dependencies.data(), next.dependencyCount,
                                 next.dependencies);
            !cr)
            return cr;
        output = next;
        return Core::RuntimeResult::Success();
    } catch (...) {
        return DocumentError("Model decode exception");
    }
}

} // namespace

Core::RuntimeResult DecodeModelDocumentStorage(WorldValue value, ModelDecodedStorage& storage,
                                               ModelDocument& output) noexcept {
    try {
        std::uint32_t nodeCount = 0, overrideCount = 0, depCount = 0;
        ModelDocumentName name{};
        auto pr = ParseModelBody(value, storage.nodes, nodeCount, storage.overrides, overrideCount,
                                 storage.dependencies, depCount, name);
        if (!pr)
            return pr;

        ModelDocument next{};
        next.version = kModelDocumentVersion;
        next.name = name;
        next.nodes = nodeCount ? storage.nodes.data() : nullptr;
        next.nodeCount = nodeCount;
        next.overrides = overrideCount ? storage.overrides.data() : nullptr;
        next.overrideCount = overrideCount;
        next.dependencies = depCount ? storage.dependencies.data() : nullptr;
        next.dependencyCount = depCount;
        output = next;
        return Core::RuntimeResult::Success();
    } catch (...) {
        return DocumentError("Model document storage exception");
    }
}

Core::RuntimeResult DecodeModelDocument(WorldValue value, PlanDecodeContext& context,
                                        ModelDocument& output) noexcept {
    try {
        std::array<ModelNodeDesc, kMaxModelNodes - 1> nodes{};
        std::array<ModelSlotOverride, (kMaxModelNodes - 1) * Asset::kMaxMeshSlots> overrides{};
        std::array<ModelDependencyDesc, kMaxModelDependencies> deps{};
        std::uint32_t nodeCount = 0, overrideCount = 0, depCount = 0;
        ModelDocumentName name{};
        auto pr =
            ParseModelBody(value, nodes, nodeCount, overrides, overrideCount, deps, depCount, name);
        if (!pr)
            return pr;

        ModelDocument next{};
        next.version = kModelDocumentVersion;
        next.name = name;
        next.nodeCount = nodeCount;
        next.overrideCount = overrideCount;
        next.dependencyCount = depCount;
        if (auto cr = CopyToPlan(context, nodes.data(), nodeCount, next.nodes); !cr)
            return cr;
        if (auto cr = CopyToPlan(context, overrides.data(), overrideCount, next.overrides); !cr)
            return cr;
        if (auto cr = CopyToPlan(context, deps.data(), depCount, next.dependencies); !cr)
            return cr;
        output = next;
        return Core::RuntimeResult::Success();
    } catch (...) {
        return DocumentError("Model document exception");
    }
}

Core::RuntimeResult DecodeCookedModel(const Asset::CookedPayloadView& view,
                                      PlanDecodeContext& context, ModelDocument& output) noexcept {
    return DecodeModelInternal(view, nullptr, context, output);
}

Core::RuntimeResult DecodeCookedModel(const Asset::CookedPayloadView& view,
                                      const Asset::ProjectContentDesc& catalog,
                                      PlanDecodeContext& context, ModelDocument& output) noexcept {
    return DecodeModelInternal(view, &catalog, context, output);
}

Core::RuntimeResult DecodeCookedModel(const Asset::CookedPayloadView& view,
                                      const Asset::ProjectContentDesc& catalog,
                                      ModelDecodedStorage& storage,
                                      ModelDocument& output) noexcept {
    try {
        ModelDocument next{};
        auto r = DecodeModelCore(view, &catalog, storage, next);
        if (!r)
            return r;
        next.nodes = next.nodeCount ? storage.nodes.data() : nullptr;
        next.overrides = next.overrideCount ? storage.overrides.data() : nullptr;
        next.dependencies = next.dependencyCount ? storage.dependencies.data() : nullptr;
        output = next;
        return Core::RuntimeResult::Success();
    } catch (...) {
        return DocumentError("Model decode storage exception");
    }
}

} // namespace JetEngine::SceneFramework
