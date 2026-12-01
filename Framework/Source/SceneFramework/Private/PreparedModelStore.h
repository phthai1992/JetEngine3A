#pragma once
#include "ModelDocument.h"
#include "MeshSections.h"
#include "PlanDecodeContext.h"
#include "PreparedModel.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace JetEngine::SceneFramework::Detail {

inline constexpr std::uint32_t kMaxPreparedModels = 64;
inline constexpr std::uint32_t kMaxPreparedLayouts = 64;
inline constexpr std::uint32_t kMaxPreparedModelBatches = 16;

struct StoredMeshLayout final {
    Asset::AssetId meshId{};
    Asset::ContentKey meshKey{};
    bool isSectioned = false;
    std::uint32_t layoutRevision = 0;
    std::uint32_t slotCount = 0;
    std::uint32_t usedSlotMask = 0;
    std::array<Asset::MeshSlotKey, Asset::kMaxMeshSlots> slotKeys{};
    std::array<Asset::AssetId, Asset::kMaxMeshSlots> defaultMaterials{};
};

struct StoredModelNode final {
    ModelNodeName key{};
    std::int32_t parentIndex = kModelInvalidParentIndex;
    Math::Transform localTransform = Math::Transform::Identity();
    bool isMesh = false;
    bool visible = true;
    bool legacyMaterial = false;
    std::uint32_t layoutIndex = UINT32_MAX;
    std::uint32_t firstBaseline = 0;
    std::uint32_t baselineCount = 0;
};

class PreparedModelStore final {
public:
    PreparedModelStore(PlanPool& pool, const Asset::ProjectContentDesc& catalog) noexcept;
    ~PreparedModelStore() noexcept;
    PreparedModelStore(const PreparedModelStore&) = delete;
    PreparedModelStore& operator=(const PreparedModelStore&) = delete;

    // Preflight layout/model registration into the shared 4 MiB PlanPool.
    Core::RuntimeResult ClaimLayout(Asset::AssetId meshId, Asset::ContentKey meshKey,
                                    bool isSectioned, const Asset::MeshSectionsView* sections,
                                    std::uint32_t prepSlot, std::uint32_t& outLayoutIndex);
    bool FindLiveLayout(Asset::AssetId meshId, Asset::ContentKey expectedKey,
                        std::uint32_t prepSlot, std::uint32_t& outLayoutIndex) noexcept;

    Core::RuntimeResult ClaimModel(const ModelDocument& doc, std::uint32_t prepSlot,
                                   std::uint32_t& outModelIndex);
    bool FindLiveModelForPrep(Asset::AssetId modelId, Asset::ContentKey expectedKey,
                              std::uint32_t prepSlot, std::uint32_t& outModelIndex) noexcept;

    void TransferLevelModels(const Asset::AssetId* modelIds, std::uint32_t count,
                             std::uint32_t levelSlot, std::uint32_t levelGeneration) noexcept;
    void SetLevelSlotState(std::uint32_t levelSlot, bool ready,
                           std::uint32_t levelGeneration = 0) noexcept;
    void ReleasePrepSlot(std::uint32_t prepSlot) noexcept;
    void ReleaseLevelSlot(std::uint32_t levelSlot) noexcept;
    void ClearAll() noexcept;

    [[nodiscard]] bool IsLevelReady(std::uint32_t levelSlot) const noexcept {
        return levelSlot < 16 && levelReady_[levelSlot];
    }

    // Read-only immutable definition queries for PreparedLevel / diagnostics.
    Core::RuntimeResult GetModelDefinition(Asset::AssetId modelId, const StoredModelNode*& outNodes,
                                           std::uint32_t& outNodeCount,
                                           const ModelSlotOverride*& outBaselines,
                                           std::uint32_t& outBaselineCount,
                                           std::size_t& outComponentBytes) const noexcept;
    Core::RuntimeResult
    BuildNodeMeshSettings(const StoredModelNode& node, const ModelSlotOverride* baselines,
                          GameFramework::PlayMeshSectionsSettings& out) const noexcept;
    Core::RuntimeResult
    DescribeLayoutForLevel(std::uint32_t levelSlot, Asset::AssetId meshId,
                           GameFramework::PlayMeshSectionsSettings& out) const noexcept;
    Core::RuntimeResult AppendModelAssetDependencies(const Asset::AssetId* modelIds,
                                                     std::uint32_t modelCount, Asset::AssetId* deps,
                                                     std::uint32_t capacity,
                                                     std::uint32_t& inOutCount) const noexcept;

    // Provider-seat queries & mutable instance overlay batch isolation.
    Core::RuntimeResult DescribePreparedModels(std::uint32_t slot,
                                               std::uint32_t& outCount) const noexcept;
    Core::RuntimeResult FindPreparedModel(std::uint32_t slot, Asset::AssetId modelId,
                                          GameFramework::PreparedModelInfo& outInfo) const noexcept;
    Core::RuntimeResult
    DescribePreparedModelAt(std::uint32_t slot, std::uint32_t index,
                            GameFramework::PreparedModelInfo& outInfo) const noexcept;
    Core::RuntimeResult ReserveBatch(std::uint32_t slot, std::uint32_t modelIndex,
                                     const GameFramework::PlayModelDesc& desc,
                                     const GameFramework::PlayLimits& limits,
                                     std::size_t ownerTypeSize,
                                     GameFramework::CompositionRequirements& outReq,
                                     std::uint64_t& outBatchId) noexcept;
    Core::RuntimeResult
    ComposeNode(std::uint64_t batchId, std::uint32_t nodeIndex, GameFramework::ModelNodeKey& outKey,
                std::int32_t& outParent, Math::Transform& outTx, bool& outIsMesh, bool& outVisible,
                GameFramework::PlayMeshSectionsSettings& outMesh) const noexcept;
    Core::RuntimeResult FinishBatch(std::uint64_t batchId) noexcept;
    Core::RuntimeResult CancelBatch(std::uint64_t batchId) noexcept;

private:
    struct LayoutEntry final {
        explicit LayoutEntry(PlanPool& p) noexcept : storage(p) {
        }
        bool occupied = false;
        std::uint32_t generation = 1;
        Asset::AssetId meshId{};
        Asset::ContentKey meshKey{};
        StoredMeshLayout* payload = nullptr;
        PlanDecodeContext storage;
        std::uint16_t levelMask = 0;
        std::uint8_t prepMask = 0;
    };

    struct ModelEntry final {
        explicit ModelEntry(PlanPool& p) noexcept : storage(p) {
        }
        bool occupied = false;
        std::uint32_t generation = 1;
        Asset::AssetId modelId{};
        Asset::ContentKey contentKey{};
        ModelDocumentName name{};
        std::uint32_t nodeCount = 0;
        std::uint32_t baselineCount = 0;
        std::uint32_t layoutRefCount = 0;
        std::size_t componentBytes = 0;
        StoredModelNode* nodes = nullptr;
        ModelSlotOverride* baselines = nullptr;
        std::uint32_t* layoutRefs = nullptr;
        PlanDecodeContext storage;
        std::uint16_t levelMask = 0;
        std::uint8_t prepMask = 0;
    };

    struct BatchEntry final {
        explicit BatchEntry(PlanPool& p) noexcept : storage(p) {
        }
        bool occupied = false;
        std::uint64_t id = 0;
        std::uint32_t modelIndex = UINT32_MAX;
        std::uint32_t modelGen = 0;
        const GameFramework::PlayModelNodeOverride* overrides = nullptr;
        std::uint32_t overrideCount = 0;
        PlanDecodeContext storage;
    };

    void PruneUnclaimed() noexcept;
    bool ValidLayoutMaterial(Asset::AssetId matId) const noexcept;

    PlanPool& pool_;
    const Asset::ProjectContentDesc& catalog_;
    std::array<LayoutEntry, kMaxPreparedLayouts> layouts_;
    std::array<ModelEntry, kMaxPreparedModels> models_;
    std::array<BatchEntry, kMaxPreparedModelBatches> batches_;
    std::array<bool, 16> levelReady_{};
    std::array<std::uint32_t, 16> levelGenerations_{};
    std::uint64_t nextBatchId_ = 1;
};

} // namespace JetEngine::SceneFramework::Detail
