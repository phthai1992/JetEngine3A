#include "PreparedModelStore.h"
#include "DocumentValidation.h"
#include "SceneComponent.h"
#include "StaticMeshComponent.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace JetEngine::SceneFramework::Detail {
namespace {

bool ValidTransform(const Math::Transform& local) noexcept {
    const float fields[] = {
        static_cast<float>(local.translation.x), static_cast<float>(local.translation.y),
        static_cast<float>(local.translation.z), static_cast<float>(local.scale.x),
        static_cast<float>(local.scale.y),       static_cast<float>(local.scale.z),
        static_cast<float>(local.rotation.x),    static_cast<float>(local.rotation.y),
        static_cast<float>(local.rotation.z),    static_cast<float>(local.rotation.w)};
    for (float f : fields)
        if (!std::isfinite(f))
            return false;
    double norm = 0.0;
    for (int i = 6; i < 10; ++i)
        norm += double(fields[i]) * fields[i];
    if (std::fabs(norm - 1.0) > 0.0001)
        return false;
    for (int i = 3; i < 6; ++i)
        if (std::fabs(fields[i]) <= 1e-6f)
            return false;
    return true;
}

template <class Array, std::size_t... Is>
Array MakeContextArray(PlanPool& p, std::index_sequence<Is...>) noexcept {
    return Array{((void)Is, typename Array::value_type(p))...};
}

} // namespace

PreparedModelStore::PreparedModelStore(PlanPool& pool,
                                       const Asset::ProjectContentDesc& catalog) noexcept
    : pool_(pool), catalog_(catalog), layouts_(MakeContextArray<decltype(layouts_)>(
                                          pool, std::make_index_sequence<kMaxPreparedLayouts>{})),
      models_(MakeContextArray<decltype(models_)>(pool,
                                                  std::make_index_sequence<kMaxPreparedModels>{})),
      batches_(MakeContextArray<decltype(batches_)>(
          pool, std::make_index_sequence<kMaxPreparedModelBatches>{})) {
}

PreparedModelStore::~PreparedModelStore() noexcept {
    ClearAll();
}

void PreparedModelStore::ClearAll() noexcept {
    for (auto& b : batches_) {
        b.storage.Reset();
        b.occupied = false;
        b.id = 0;
        b.overrides = nullptr;
        b.overrideCount = 0;
    }
    for (auto& m : models_) {
        m.storage.Reset();
        m.occupied = false;
        m.nodes = nullptr;
        m.baselines = nullptr;
        m.layoutRefs = nullptr;
        m.levelMask = 0;
        m.prepMask = 0;
    }
    for (auto& l : layouts_) {
        l.storage.Reset();
        l.occupied = false;
        l.payload = nullptr;
        l.levelMask = 0;
        l.prepMask = 0;
    }
    levelReady_ = {};
    levelGenerations_ = {};
}

bool PreparedModelStore::ValidLayoutMaterial(Asset::AssetId matId) const noexcept {
    return matId.IsValid() && HasCatalogKind(catalog_, matId, Asset::AssetKind::Material);
}

bool PreparedModelStore::FindLiveLayout(Asset::AssetId meshId, Asset::ContentKey expectedKey,
                                        std::uint32_t prepSlot,
                                        std::uint32_t& outLayoutIndex) noexcept {
    if (prepSlot >= 5)
        return false;
    for (std::uint32_t i = 0; i < kMaxPreparedLayouts; ++i) {
        auto& e = layouts_[i];
        if (!e.occupied || e.meshId != meshId || e.meshKey != expectedKey)
            continue;
        e.prepMask |= static_cast<std::uint8_t>(1u << prepSlot);
        outLayoutIndex = i;
        return true;
    }
    return false;
}

Core::RuntimeResult PreparedModelStore::ClaimLayout(Asset::AssetId meshId,
                                                    Asset::ContentKey meshKey, bool isSectioned,
                                                    const Asset::MeshSectionsView* sections,
                                                    std::uint32_t prepSlot,
                                                    std::uint32_t& outLayoutIndex) {
    if (prepSlot >= 5 || !meshId.IsValid() || !meshKey.IsValid()) {
        return DocumentError("PreparedModelStore layout args",
                             Core::RuntimeResultCode::InvalidArgument);
    }
    if (FindLiveLayout(meshId, meshKey, prepSlot, outLayoutIndex)) {
        if (layouts_[outLayoutIndex].payload &&
            layouts_[outLayoutIndex].payload->isSectioned != isSectioned) {
            return DocumentError("PreparedModelStore layout kind conflict");
        }
        return Core::RuntimeResult::Success();
    }
    std::uint32_t freeSlot = UINT32_MAX;
    for (std::uint32_t i = 0; i < kMaxPreparedLayouts; ++i) {
        if (!layouts_[i].occupied) {
            freeSlot = i;
            break;
        }
    }
    if (freeSlot == UINT32_MAX) {
        return DocumentError("PreparedModelStore 64-layout cap exceeded",
                             Core::RuntimeResultCode::CapacityExceeded);
    }

    auto& entry = layouts_[freeSlot];
    StoredMeshLayout* payload = nullptr;
    auto ar = entry.storage.Create(payload);
    if (!ar)
        return ar;

    payload->meshId = meshId;
    payload->meshKey = meshKey;
    payload->isSectioned = isSectioned;
    if (isSectioned) {
        if (!sections || sections->assetId != meshId || !sections->slotCount ||
            sections->slotCount > Asset::kMaxMeshSlots) {
            entry.storage.Reset();
            return DocumentError("PreparedModelStore invalid sectioned mesh layout");
        }
        payload->layoutRevision = sections->layoutRevision;
        payload->slotCount = sections->slotCount;
        payload->usedSlotMask = sections->usedSlotMask;
        for (std::uint32_t s = 0; s < sections->slotCount; ++s) {
            if (!sections->slots[s].key.IsValid()) {
                entry.storage.Reset();
                return DocumentError("PreparedModelStore invalid slot key");
            }
            if ((sections->usedSlotMask & (1u << s)) != 0u &&
                !ValidLayoutMaterial(sections->slots[s].defaultMaterial)) {
                entry.storage.Reset();
                return DocumentError("PreparedModelStore missing used slot default material");
            }
            payload->slotKeys[s] = sections->slots[s].key;
            payload->defaultMaterials[s] = sections->slots[s].defaultMaterial;
        }
    } else {
        payload->layoutRevision = 0;
        payload->slotCount = 1;
        payload->usedSlotMask = 1;
        (void)Asset::TryMakeMeshSlotKey("material", payload->slotKeys[0]);
        payload->defaultMaterials[0] = {};
    }

    entry.occupied = true;
    entry.meshId = meshId;
    entry.meshKey = meshKey;
    entry.payload = payload;
    entry.levelMask = 0;
    entry.prepMask = static_cast<std::uint8_t>(1u << prepSlot);
    outLayoutIndex = freeSlot;
    return Core::RuntimeResult::Success();
}

bool PreparedModelStore::FindLiveModelForPrep(Asset::AssetId modelId, Asset::ContentKey expectedKey,
                                              std::uint32_t prepSlot,
                                              std::uint32_t& outModelIndex) noexcept {
    if (prepSlot >= 5)
        return false;
    for (std::uint32_t i = 0; i < kMaxPreparedModels; ++i) {
        auto& e = models_[i];
        if (!e.occupied || e.modelId != modelId || e.contentKey != expectedKey)
            continue;
        e.prepMask |= static_cast<std::uint8_t>(1u << prepSlot);
        for (std::uint32_t l = 0; l < e.layoutRefCount; ++l) {
            layouts_[e.layoutRefs[l]].prepMask |= static_cast<std::uint8_t>(1u << prepSlot);
        }
        outModelIndex = i;
        return true;
    }
    return false;
}

Core::RuntimeResult PreparedModelStore::ClaimModel(const ModelDocument& doc, std::uint32_t prepSlot,
                                                   std::uint32_t& outModelIndex) {
    if (prepSlot >= 5 || !doc.id.IsValid() || !doc.key.IsValid() || doc.nodeCount == 0 ||
        doc.nodeCount >= kMaxModelNodes) {
        return DocumentError("PreparedModelStore model document invalid");
    }
    if (FindLiveModelForPrep(doc.id, doc.key, prepSlot, outModelIndex)) {
        return Core::RuntimeResult::Success();
    }
    std::uint32_t freeSlot = UINT32_MAX;
    for (std::uint32_t i = 0; i < kMaxPreparedModels; ++i) {
        if (!models_[i].occupied) {
            freeSlot = i;
            break;
        }
    }
    if (freeSlot == UINT32_MAX) {
        return DocumentError("PreparedModelStore 64-model cap exceeded",
                             Core::RuntimeResultCode::CapacityExceeded);
    }

    auto& entry = models_[freeSlot];
    void* rawNodes = nullptr;
    auto nr = entry.storage.Allocate(sizeof(StoredModelNode) * doc.nodeCount,
                                     alignof(StoredModelNode), rawNodes);
    if (!nr) {
        entry.storage.Reset();
        return nr;
    }
    auto* storedNodes = new (rawNodes) StoredModelNode[doc.nodeCount]{};

    ModelSlotOverride* storedBaselines = nullptr;
    if (doc.overrideCount > 0) {
        void* rawOv = nullptr;
        auto br = entry.storage.Allocate(sizeof(ModelSlotOverride) * doc.overrideCount,
                                         alignof(ModelSlotOverride), rawOv);
        if (!br) {
            entry.storage.Reset();
            return br;
        }
        storedBaselines = new (rawOv) ModelSlotOverride[doc.overrideCount]{};
        std::copy_n(doc.overrides, doc.overrideCount, storedBaselines);
    }

    std::array<std::uint32_t, kMaxPreparedLayouts> layoutRefs{};
    std::uint32_t layoutRefCount = 0;
    std::size_t compBytes = 0;

    for (std::uint32_t n = 0; n < doc.nodeCount; ++n) {
        const auto& src = doc.nodes[n];
        auto& dst = storedNodes[n];
        dst.key = src.name;
        dst.parentIndex = src.parentIndex;
        dst.localTransform = src.localTransform;
        dst.isMesh = src.isMesh;
        dst.visible = src.visible;
        dst.legacyMaterial = src.legacyMaterial;
        dst.firstBaseline = src.firstOverride;
        dst.baselineCount = src.overrideCount;

        compBytes += src.isMesh ? sizeof(GameFramework::StaticMeshComponent)
                                : sizeof(GameFramework::SceneComponent);
        if (!src.isMesh) {
            dst.layoutIndex = UINT32_MAX;
            continue;
        }

        std::uint32_t layoutIdx = UINT32_MAX;
        if (!FindLiveLayout(src.mesh, src.meshKey, prepSlot, layoutIdx)) {
            entry.storage.Reset();
            return DocumentError("Model mesh layout missing or unresolved before ClaimModel");
        }
        const auto* layout = layouts_[layoutIdx].payload;
        if (!layout) {
            entry.storage.Reset();
            return DocumentError("Model layout payload null");
        }
        if (layout->isSectioned) {
            if (src.legacyMaterial) {
                entry.storage.Reset();
                return DocumentError("Sectioned mesh node forbids legacy singular material");
            }
            for (std::uint32_t b = 0; b < src.overrideCount; ++b) {
                const auto& ov = doc.overrides[src.firstOverride + b];
                if (!ValidLayoutMaterial(ov.material)) {
                    entry.storage.Reset();
                    return DocumentError("Model node baseline material missing or wrong kind");
                }
                bool slotOk = false;
                for (std::uint32_t s = 0; s < layout->slotCount; ++s) {
                    if (layout->slotKeys[s] == ov.slotKey) {
                        slotOk = true;
                        break;
                    }
                }
                if (!slotOk) {
                    entry.storage.Reset();
                    return DocumentError("Model node baseline names unknown mesh slot key");
                }
            }
        } else {
            if (!src.legacyMaterial || src.overrideCount != 1 ||
                doc.overrides[src.firstOverride].slotKey.View() != "material" ||
                !ValidLayoutMaterial(doc.overrides[src.firstOverride].material)) {
                entry.storage.Reset();
                return DocumentError("Legacy mesh node requires valid singular material");
            }
        }

        dst.layoutIndex = layoutIdx;
        bool refDup = false;
        for (std::uint32_t k = 0; k < layoutRefCount; ++k) {
            if (layoutRefs[k] == layoutIdx) {
                refDup = true;
                break;
            }
        }
        if (!refDup)
            layoutRefs[layoutRefCount++] = layoutIdx;
    }

    std::uint32_t* storedRefs = nullptr;
    if (layoutRefCount > 0) {
        void* rawRefs = nullptr;
        auto rr = entry.storage.Allocate(sizeof(std::uint32_t) * layoutRefCount,
                                         alignof(std::uint32_t), rawRefs);
        if (!rr) {
            entry.storage.Reset();
            return rr;
        }
        storedRefs = new (rawRefs) std::uint32_t[layoutRefCount]{};
        std::copy_n(layoutRefs.data(), layoutRefCount, storedRefs);
    }

    entry.occupied = true;
    entry.modelId = doc.id;
    entry.contentKey = doc.key;
    entry.name = doc.name;
    entry.nodeCount = doc.nodeCount;
    entry.baselineCount = doc.overrideCount;
    entry.layoutRefCount = layoutRefCount;
    entry.componentBytes = compBytes;
    entry.nodes = storedNodes;
    entry.baselines = storedBaselines;
    entry.layoutRefs = storedRefs;
    entry.levelMask = 0;
    entry.prepMask = static_cast<std::uint8_t>(1u << prepSlot);
    outModelIndex = freeSlot;
    return Core::RuntimeResult::Success();
}

void PreparedModelStore::TransferLevelModels(const Asset::AssetId* modelIds, std::uint32_t count,
                                             std::uint32_t levelSlot,
                                             std::uint32_t levelGeneration) noexcept {
    if (levelSlot >= 16)
        return;
    const auto lBit = static_cast<std::uint16_t>(1u << levelSlot);
    for (std::uint32_t k = 0; k < count; ++k) {
        const auto mId = modelIds[k];
        for (auto& m : models_) {
            if (!m.occupied || m.modelId != mId)
                continue;
            m.levelMask |= lBit;
            for (std::uint32_t l = 0; l < m.layoutRefCount; ++l) {
                if (m.layoutRefs[l] < kMaxPreparedLayouts && layouts_[m.layoutRefs[l]].occupied) {
                    layouts_[m.layoutRefs[l]].levelMask |= lBit;
                }
            }
            break;
        }
    }
    levelReady_[levelSlot] = true;
    levelGenerations_[levelSlot] = levelGeneration;
}

Core::RuntimeResult PreparedModelStore::DescribeLayoutForLevel(
    std::uint32_t levelSlot, Asset::AssetId meshId,
    GameFramework::PlayMeshSectionsSettings& out) const noexcept {
    if (levelSlot >= 16 || !meshId.IsValid())
        return DocumentError("Invalid layout query", Core::RuntimeResultCode::InvalidArgument);
    const auto lBit = static_cast<std::uint16_t>(1u << levelSlot);
    for (const auto& l : layouts_) {
        if (!l.occupied || (l.levelMask & lBit) == 0u || l.meshId != meshId || !l.payload)
            continue;
        GameFramework::PlayMeshSectionsSettings s{};
        s.mesh = l.payload->meshId;
        s.meshKey = l.payload->meshKey;
        s.legacySingleton = !l.payload->isSectioned;
        s.layoutRevision = l.payload->isSectioned ? l.payload->layoutRevision : 0u;
        s.slotCount = l.payload->slotCount;
        s.usedSlotMask = l.payload->usedSlotMask;
        s.slotKeys = l.payload->slotKeys;
        s.baseMaterials = l.payload->defaultMaterials;
        out = s;
        return Core::RuntimeResult::Success();
    }
    return DocumentError("Sectioned mesh layout not found in Level",
                         Core::RuntimeResultCode::NotFound);
}

void PreparedModelStore::SetLevelSlotState(std::uint32_t levelSlot, bool ready,
                                           std::uint32_t levelGeneration) noexcept {
    if (levelSlot >= 16)
        return;
    levelReady_[levelSlot] = ready;
    if (levelGeneration)
        levelGenerations_[levelSlot] = levelGeneration;
}

void PreparedModelStore::ReleasePrepSlot(std::uint32_t prepSlot) noexcept {
    if (prepSlot >= 5)
        return;
    const auto pBit = static_cast<std::uint8_t>(1u << prepSlot);
    for (auto& m : models_) {
        if (m.occupied)
            m.prepMask = static_cast<std::uint8_t>(m.prepMask & ~pBit);
    }
    for (auto& l : layouts_) {
        if (l.occupied)
            l.prepMask = static_cast<std::uint8_t>(l.prepMask & ~pBit);
    }
    PruneUnclaimed();
}

void PreparedModelStore::ReleaseLevelSlot(std::uint32_t levelSlot) noexcept {
    if (levelSlot >= 16)
        return;
    const auto lBit = static_cast<std::uint16_t>(1u << levelSlot);
    levelReady_[levelSlot] = false;
    levelGenerations_[levelSlot] = 0;
    for (auto& m : models_) {
        if (m.occupied)
            m.levelMask = static_cast<std::uint16_t>(m.levelMask & ~lBit);
    }
    for (auto& l : layouts_) {
        if (l.occupied)
            l.levelMask = static_cast<std::uint16_t>(l.levelMask & ~lBit);
    }
    PruneUnclaimed();
}

void PreparedModelStore::PruneUnclaimed() noexcept {
    for (auto& m : models_) {
        if (m.occupied && m.levelMask == 0u && m.prepMask == 0u) {
            m.storage.Reset();
            m.occupied = false;
            m.modelId = {};
            m.contentKey = {};
            m.name = {};
            m.nodes = nullptr;
            m.baselines = nullptr;
            m.layoutRefs = nullptr;
            m.nodeCount = 0;
            m.baselineCount = 0;
            m.layoutRefCount = 0;
            m.componentBytes = 0;
            if (m.generation != UINT32_MAX)
                ++m.generation;
        }
    }
    for (auto& l : layouts_) {
        if (l.occupied && l.levelMask == 0u && l.prepMask == 0u) {
            l.storage.Reset();
            l.occupied = false;
            l.meshId = {};
            l.meshKey = {};
            l.payload = nullptr;
            if (l.generation != UINT32_MAX)
                ++l.generation;
        }
    }
}

Core::RuntimeResult PreparedModelStore::GetModelDefinition(
    Asset::AssetId modelId, const StoredModelNode*& outNodes, std::uint32_t& outNodeCount,
    const ModelSlotOverride*& outBaselines, std::uint32_t& outBaselineCount,
    std::size_t& outComponentBytes) const noexcept {
    for (const auto& m : models_) {
        if (m.occupied && m.modelId == modelId) {
            outNodes = m.nodes;
            outNodeCount = m.nodeCount;
            outBaselines = m.baselines;
            outBaselineCount = m.baselineCount;
            outComponentBytes = m.componentBytes;
            return Core::RuntimeResult::Success();
        }
    }
    return DocumentError("Prepared model definition missing", Core::RuntimeResultCode::NotFound);
}

Core::RuntimeResult PreparedModelStore::BuildNodeMeshSettings(
    const StoredModelNode& node, const ModelSlotOverride* baselines,
    GameFramework::PlayMeshSectionsSettings& out) const noexcept {
    if (!node.isMesh || node.layoutIndex >= kMaxPreparedLayouts ||
        !layouts_[node.layoutIndex].occupied || !layouts_[node.layoutIndex].payload) {
        return DocumentError("Prepared model node layout missing");
    }
    const auto& layout = *layouts_[node.layoutIndex].payload;
    GameFramework::PlayMeshSectionsSettings s{};
    s.mesh = layout.meshId;
    s.meshKey = layout.meshKey;
    s.legacySingleton = !layout.isSectioned;
    s.layoutRevision = layout.isSectioned ? layout.layoutRevision : 0u;
    s.slotCount = layout.slotCount;
    s.usedSlotMask = layout.usedSlotMask;
    s.slotKeys = layout.slotKeys;
    s.baseMaterials = layout.defaultMaterials;
    for (std::uint32_t b = 0; b < node.baselineCount; ++b) {
        const auto& base = baselines[node.firstBaseline + b];
        for (std::uint32_t idx = 0; idx < layout.slotCount; ++idx) {
            if (layout.slotKeys[idx] == base.slotKey) {
                s.baseMaterials[idx] = base.material;
                s.modelNodeMask |= (1u << idx);
                break;
            }
        }
    }
    out = s;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PreparedModelStore::AppendModelAssetDependencies(
    const Asset::AssetId* modelIds, std::uint32_t modelCount, Asset::AssetId* deps,
    std::uint32_t capacity, std::uint32_t& inOutCount) const noexcept {
    auto pushUnique = [&](Asset::AssetId id) -> Core::RuntimeResult {
        if (!id.IsValid())
            return Core::RuntimeResult::Success();
        for (std::uint32_t i = 0; i < inOutCount; ++i) {
            if (deps[i] == id)
                return Core::RuntimeResult::Success();
        }
        if (inOutCount >= capacity) {
            return DocumentError("Level effective demand cap exceeded by model assets",
                                 Core::RuntimeResultCode::CapacityExceeded);
        }
        deps[inOutCount++] = id;
        return Core::RuntimeResult::Success();
    };
    for (std::uint32_t k = 0; k < modelCount; ++k) {
        const StoredModelNode* nodes = nullptr;
        const ModelSlotOverride* baselines = nullptr;
        std::uint32_t nodeCount = 0, baselineCount = 0;
        std::size_t compBytes = 0;
        auto r =
            GetModelDefinition(modelIds[k], nodes, nodeCount, baselines, baselineCount, compBytes);
        if (!r)
            return r;
        for (std::uint32_t n = 0; n < nodeCount; ++n) {
            if (!nodes[n].isMesh)
                continue;
            GameFramework::PlayMeshSectionsSettings settings{};
            r = BuildNodeMeshSettings(nodes[n], baselines, settings);
            if (!r)
                return r;
            r = pushUnique(settings.mesh);
            if (!r)
                return r;
            for (std::uint32_t s = 0; s < settings.slotCount; ++s) {
                if ((settings.usedSlotMask & (1u << s)) != 0u) {
                    r = pushUnique(settings.baseMaterials[s]);
                    if (!r)
                        return r;
                }
            }
        }
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult
PreparedModelStore::DescribePreparedModels(std::uint32_t slot,
                                           std::uint32_t& outCount) const noexcept {
    if (slot >= 16)
        return DocumentError("Invalid Level slot", Core::RuntimeResultCode::InvalidArgument);
    if (!levelReady_[slot])
        return DocumentError("Level models still preparing",
                             Core::RuntimeResultCode::InvalidTransition);
    const auto lBit = static_cast<std::uint16_t>(1u << slot);
    std::uint32_t count = 0;
    for (const auto& m : models_) {
        if (m.occupied && (m.levelMask & lBit) != 0u)
            ++count;
    }
    outCount = count;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult
PreparedModelStore::FindPreparedModel(std::uint32_t slot, Asset::AssetId modelId,
                                      GameFramework::PreparedModelInfo& outInfo) const noexcept {
    if (slot >= 16)
        return DocumentError("Invalid Level slot", Core::RuntimeResultCode::InvalidArgument);
    if (!levelReady_[slot])
        return DocumentError("Level models still preparing",
                             Core::RuntimeResultCode::InvalidTransition);
    if (!modelId.IsValid())
        return DocumentError("Invalid model ID", Core::RuntimeResultCode::InvalidArgument);
    const auto lBit = static_cast<std::uint16_t>(1u << slot);
    for (std::uint32_t i = 0; i < kMaxPreparedModels; ++i) {
        const auto& m = models_[i];
        if (!m.occupied || (m.levelMask & lBit) == 0u || m.modelId != modelId)
            continue;
        GameFramework::PreparedModelInfo info{};
        info.ref.levelSlot = slot;
        info.ref.levelGeneration = levelGenerations_[slot];
        info.ref.modelIndex = i;
        info.ref.modelGeneration = m.generation;
        info.ref.modelId = m.modelId;
        info.ref.contentKey = m.contentKey;
        const auto copyLen =
            std::min<std::size_t>(m.name.length, GameFramework::kMaxModelNodeKeyBytes);
        (void)GameFramework::TryMakeModelNodeKey(std::string_view(m.name.bytes.data(), copyLen),
                                                 info.name);
        info.nodeCount = m.nodeCount;
        info.overrideCount = m.baselineCount;
        outInfo = info;
        return Core::RuntimeResult::Success();
    }
    return DocumentError("Prepared model not found in Level", Core::RuntimeResultCode::NotFound);
}

Core::RuntimeResult PreparedModelStore::DescribePreparedModelAt(
    std::uint32_t slot, std::uint32_t index,
    GameFramework::PreparedModelInfo& outInfo) const noexcept {
    if (slot >= 16)
        return DocumentError("Invalid Level slot", Core::RuntimeResultCode::InvalidArgument);
    if (!levelReady_[slot])
        return DocumentError("Level models still preparing",
                             Core::RuntimeResultCode::InvalidTransition);
    const auto lBit = static_cast<std::uint16_t>(1u << slot);
    std::uint32_t seen = 0;
    for (std::uint32_t i = 0; i < kMaxPreparedModels; ++i) {
        const auto& m = models_[i];
        if (!m.occupied || (m.levelMask & lBit) == 0u)
            continue;
        if (seen == index)
            return FindPreparedModel(slot, m.modelId, outInfo);
        ++seen;
    }
    return DocumentError("Prepared model index out of range", Core::RuntimeResultCode::NotFound);
}

Core::RuntimeResult PreparedModelStore::ReserveBatch(std::uint32_t slot, std::uint32_t modelIndex,
                                                     const GameFramework::PlayModelDesc& desc,
                                                     const GameFramework::PlayLimits& limits,
                                                     std::size_t ownerTypeSize,
                                                     GameFramework::CompositionRequirements& outReq,
                                                     std::uint64_t& outBatchId) noexcept {
    if (slot >= 16)
        return DocumentError("Invalid Level slot", Core::RuntimeResultCode::InvalidArgument);
    if (!levelReady_[slot])
        return DocumentError("Model batch reserved before Prepared",
                             Core::RuntimeResultCode::InvalidTransition);
    if (modelIndex >= kMaxPreparedModels)
        return DocumentError("Invalid model index", Core::RuntimeResultCode::Cancelled);
    const auto& m = models_[modelIndex];
    const auto lBit = static_cast<std::uint16_t>(1u << slot);
    if (!m.occupied || (m.levelMask & lBit) == 0u) {
        return DocumentError("Model reference expired or foreign to Level",
                             Core::RuntimeResultCode::Cancelled);
    }
    if (!ValidTransform(desc.transform)) {
        return DocumentError("PlayModelDesc invalid placement",
                             Core::RuntimeResultCode::InvalidArgument);
    }
    if (m.nodeCount + 1 > limits.maxComponentsPerOwner || ownerTypeSize > limits.maxObjectBytes ||
        sizeof(GameFramework::StaticMeshComponent) > limits.maxObjectBytes) {
        return DocumentError("Model exceeds PlayLimits component/object caps",
                             Core::RuntimeResultCode::CapacityExceeded);
    }
    if (desc.overrideCount > GameFramework::kMaxPreparedModelOverrides) {
        return DocumentError("PlayModelDesc override count exceeds 64",
                             Core::RuntimeResultCode::CapacityExceeded);
    }
    if (desc.overrideCount > 0 && !desc.overrides) {
        return DocumentError("PlayModelDesc overrides pointer null",
                             Core::RuntimeResultCode::InvalidArgument);
    }

    for (std::uint32_t o = 0; o < desc.overrideCount; ++o) {
        const auto& ov = desc.overrides[o];
        if (!ov.node.IsValid() || !ov.slot.IsValid() || !ValidLayoutMaterial(ov.material)) {
            return DocumentError("PlayModelDesc override invalid node/slot/material");
        }
        const StoredModelNode* target = nullptr;
        for (std::uint32_t n = 0; n < m.nodeCount; ++n) {
            if (m.nodes[n].key.View() == ov.node.View()) {
                target = &m.nodes[n];
                break;
            }
        }
        if (!target || !target->isMesh || target->layoutIndex >= kMaxPreparedLayouts ||
            !layouts_[target->layoutIndex].payload) {
            return DocumentError("PlayModelDesc override references non-mesh or unknown node");
        }
        const auto* layout = layouts_[target->layoutIndex].payload;
        bool slotFound = false;
        for (std::uint32_t s = 0; s < layout->slotCount; ++s) {
            if (layout->slotKeys[s] == ov.slot) {
                slotFound = true;
                break;
            }
        }
        if (!slotFound)
            return DocumentError("PlayModelDesc override references unknown mesh slot");
        for (std::uint32_t prev = 0; prev < o; ++prev) {
            if (desc.overrides[prev].node == ov.node && desc.overrides[prev].slot == ov.slot) {
                return DocumentError("PlayModelDesc duplicate node/slot override");
            }
        }
    }

    std::uint32_t freeBatch = UINT32_MAX;
    for (std::uint32_t i = 0; i < kMaxPreparedModelBatches; ++i) {
        if (!batches_[i].occupied) {
            freeBatch = i;
            break;
        }
    }
    if (freeBatch == UINT32_MAX) {
        return DocumentError("PreparedModelStore batch limit reached",
                             Core::RuntimeResultCode::CapacityExceeded);
    }

    auto& batch = batches_[freeBatch];
    GameFramework::PlayModelNodeOverride* copiedOv = nullptr;
    if (desc.overrideCount > 0) {
        void* raw = nullptr;
        auto ar = batch.storage.Allocate(sizeof(GameFramework::PlayModelNodeOverride) *
                                             desc.overrideCount,
                                         alignof(GameFramework::PlayModelNodeOverride), raw);
        if (!ar) {
            batch.storage.Reset();
            return ar;
        }
        copiedOv = new (raw) GameFramework::PlayModelNodeOverride[desc.overrideCount]{};
        std::copy_n(desc.overrides, desc.overrideCount, copiedOv);
    }

    batch.occupied = true;
    batch.id = nextBatchId_++;
    batch.modelIndex = modelIndex;
    batch.modelGen = m.generation;
    batch.overrides = copiedOv;
    batch.overrideCount = desc.overrideCount;

    outReq = {};
    outReq.owners = 1;
    outReq.components = m.nodeCount;
    outReq.ownerBytes = ownerTypeSize;
    outReq.componentBytes = m.componentBytes;
    outBatchId = batch.id;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult
PreparedModelStore::ComposeNode(std::uint64_t batchId, std::uint32_t nodeIndex,
                                GameFramework::ModelNodeKey& outKey, std::int32_t& outParent,
                                Math::Transform& outTx, bool& outIsMesh, bool& outVisible,
                                GameFramework::PlayMeshSectionsSettings& outMesh) const noexcept {
    const BatchEntry* batch = nullptr;
    for (const auto& b : batches_) {
        if (b.occupied && b.id == batchId) {
            batch = &b;
            break;
        }
    }
    if (!batch || batch->modelIndex >= kMaxPreparedModels) {
        return DocumentError("Invalid model composition batch lease",
                             Core::RuntimeResultCode::Cancelled);
    }
    const auto& m = models_[batch->modelIndex];
    if (!m.occupied || m.generation != batch->modelGen || nodeIndex >= m.nodeCount) {
        return DocumentError("Stale model or node index out of range",
                             Core::RuntimeResultCode::Cancelled);
    }
    const auto& node = m.nodes[nodeIndex];
    if (!GameFramework::TryMakeModelNodeKey(node.key.View(), outKey)) {
        return DocumentError("Invalid node key");
    }
    outParent = node.parentIndex;
    outTx = node.localTransform;
    outIsMesh = node.isMesh;
    outVisible = node.visible;
    outMesh = {};
    if (node.isMesh) {
        auto r = BuildNodeMeshSettings(node, m.baselines, outMesh);
        if (!r)
            return r;
        for (std::uint32_t i = 0; i < batch->overrideCount; ++i) {
            const auto& ov = batch->overrides[i];
            if (ov.node.View() != node.key.View())
                continue;
            if (outMesh.overrides.count >= Asset::kMaxMeshSlots) {
                return DocumentError("Node override slot limit exceeded",
                                     Core::RuntimeResultCode::CapacityExceeded);
            }
            outMesh.overrides.entries[outMesh.overrides.count++] = {ov.slot, ov.material};
        }
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult PreparedModelStore::FinishBatch(std::uint64_t batchId) noexcept {
    for (auto& b : batches_) {
        if (b.occupied && b.id == batchId) {
            b.storage.Reset();
            b.occupied = false;
            b.id = 0;
            b.overrides = nullptr;
            b.overrideCount = 0;
            return Core::RuntimeResult::Success();
        }
    }
    return DocumentError("Model batch already cleared or unknown",
                         Core::RuntimeResultCode::NotFound);
}

Core::RuntimeResult PreparedModelStore::CancelBatch(std::uint64_t batchId) noexcept {
    return FinishBatch(batchId);
}

} // namespace JetEngine::SceneFramework::Detail
