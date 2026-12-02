#pragma once
#include "MeshSections.h"
#include "Core/Public/Math.h"
#include "ObjectId.h"
#include "AssetId.h"
#include "RuntimeResult.h"
#include <cstdint>
#include <cstddef>
#include <string>

namespace JetEngine::GameFramework {
namespace Detail {
class PlayAccessArena;
class PlayWorldState;
class PlaySessionAdapter;
struct PlayInternalAccess;
}
class PlayWorld;
class PlayLevel;
class PlayObject;
class PlayComponent;

enum class PlayEndReason : std::uint8_t {
    None,
    Removed,
    LevelChanged,
    SessionEnded,
    StartupFailed,
    PrepareFailed,
    StartFailed,
    UpdateFailed,
    LevelUnloaded,
    LevelActivationFailed
};
enum class PlayReferenceState : std::uint8_t { Pending, Ready, Ending, Expired };
enum class PlayRequestDisposition : std::uint8_t { Accepted, AlreadyEnding };

enum class PlayLevelState : std::uint8_t {
    Unloaded,
    Loading,
    Loaded,
    Activating,
    Active,
    Unloading,
    Failed
};
enum class PlayContentDisposition : std::uint8_t { Accepted, Coalesced, AlreadyAtTarget };
enum class PlayContentState : std::uint8_t { Queued, Running, Succeeded, Failed, Cancelled };
enum class PlayContentRootKind : std::uint8_t { WorldDocument, LevelDocument };
enum class PlayContentOperationKind : std::uint8_t {
    Unknown,
    OpenWorld,
    OpenLevel,
    LoadStreamLevel,
    PreloadStreamLevel,
    UnloadStreamLevel
};
struct PlayContentRequestId {
    std::uint64_t domain = 0, world = 0, attempt = 0;
    std::uint32_t slot = UINT32_MAX, generation = 0;
    bool IsValid() const noexcept {
        return domain && attempt && generation;
    }
};
enum class PlayStartupState : std::uint8_t { Preparing, Ready, Failed };
struct PlayStartupStatus {
    PlayStartupState state = PlayStartupState::Preparing;
    Asset::AssetId world{};
    Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
    Asset::AssetId level{};
    PlayContentRootKind rootKind = PlayContentRootKind::WorldDocument;
};
struct PlayVisualChoices {
    std::array<Asset::AssetId, 64> meshes{}, materials{};
    std::uint32_t meshCount = 0, materialCount = 0;
};
// Copied owner-thread census. Components includes roots and all non-reaped
// records; pending includes Prepared. Commands counts tagged work in the shared
// queue, never an additional allowance. Existing resource fields keep meaning.
struct PlayContentStatistics {
    std::uint64_t planCurrent = 0, planPeak = 0, planReserved = 0, nativeRequested = 0,
                  nativeReserved = 0, frameworkMetadata = 0, cpuAllocated = 0, gpuAllocated = 0,
                  gpuRetiring = 0, submitted = 0, completed = 0;
    std::uint32_t tuples = 0, meshes = 0, materials = 0, textures = 0, claims = 0, scopes = 0,
                  demands = 0, requests = 0, pending = 0, heldPackets = 0;
    std::uint32_t components = 0, pendingComponents = 0, endingComponents = 0,
                  retiringComponents = 0, componentCommands = 0;
};
enum class PlayContentRetentionReason : std::uint32_t {
    None = 0,
    LevelDemand = 1u << 0,
    PreparationOrCancellation = 1u << 1,
    ReusableCache = 1u << 2,
    HeldPacket = 1u << 3,
    IncompleteFence = 1u << 4,
    GpuClaim = 1u << 5,
    Retiring = 1u << 6,
    PendingUpload = 1u << 7,
};
inline constexpr PlayContentRetentionReason operator|(PlayContentRetentionReason a,
                                                      PlayContentRetentionReason b) noexcept {
    return static_cast<PlayContentRetentionReason>(static_cast<std::uint32_t>(a) |
                                                   static_cast<std::uint32_t>(b));
}
inline constexpr PlayContentRetentionReason& operator|=(PlayContentRetentionReason& a,
                                                        PlayContentRetentionReason b) noexcept {
    return a = (a | b);
}
inline constexpr bool HasRetentionReason(std::uint32_t mask,
                                         PlayContentRetentionReason bit) noexcept {
    return (mask & static_cast<std::uint32_t>(bit)) != 0u;
}
struct PlayContentRetentionEntry final {
    Asset::AssetId asset{};
    std::uint64_t selectionDomain = 0;
    std::uint32_t selectionIndex = UINT32_MAX, selectionGeneration = 0;
    std::uint64_t generation = 0;
    std::uint32_t reasons = 0, demands = 0, claims = 0, pins = 0, resourceUsers = 0;
    std::uint64_t currentBytes = 0, retiringBytes = 0;
    std::uint64_t submittedWatermark = 0, completedWatermark = 0;
};
struct PlayContentRetention final {
    std::uint64_t sessionGeneration = 0, deviceEpoch = 0;
    std::uint64_t submittedWatermark = 0, completedWatermark = 0;
    std::uint64_t cpuAllocatedBytes = 0, cpuMetadataBytes = 0;
    std::uint64_t gpuAllocatedBytes = 0, gpuRetiringBytes = 0;
    std::uint64_t currentBytes = 0, retiringBytes = 0;
    std::uint64_t planCurrent = 0, planPeak = 0, planReserved = 0, nativeRequested = 0,
                  nativeReserved = 0, frameworkMetadata = 0;
    std::uint32_t reasons = 0, demands = 0, claims = 0, pins = 0, tuples = 0, heldPackets = 0;
    std::uint32_t components = 0, pendingComponents = 0, endingComponents = 0,
                  retiringComponents = 0;
    std::uint32_t entryCount = 0;
    std::array<PlayContentRetentionEntry, 128> entries{};
};
struct PlayContentResult {
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    PlayContentRequestId operation{};
    PlayContentDisposition disposition = PlayContentDisposition::Accepted;
    explicit operator bool() const noexcept {
        return result.Succeeded();
    }
};
struct PlayLevelStatus {
    PlayContentRequestId operation{};
    PlayLevelState actual = PlayLevelState::Unloaded, target = PlayLevelState::Unloaded;
    PlayContentState state = PlayContentState::Queued;
    Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
    PlayContentOperationKind kind = PlayContentOperationKind::Unknown;
    Asset::AssetId asset{};
};
struct PlayLevelRef final {
    std::uint64_t world = 0, worldGeneration = 0;
    std::uint32_t index = UINT32_MAX, generation = 0;
    bool IsValid() const noexcept {
        return world && worldGeneration && index < 16 && generation;
    }
};
// Stable content observations, never live native World identity. World fields
// remain authored World assets in legacy mode and invalid in Level-root mode.
struct PlayLevelInstanceInfo final {
    Asset::AssetId worldAsset{}, levelAsset{};
    std::array<char, 65> key{};
    PlayLevelRef instance{};
    Asset::AssetId mainLevelAsset{};
};
// Inert identity data. It neither resolves globally nor keeps a scope alive.
class PlayObjectRef final {
public:
    PlayObjectRef() = default;
    bool IsValid() const noexcept {
        return object_.IsValid() && world_ && worldGeneration_;
    }
    ObjectRuntime::ObjectId Object() const noexcept {
        return object_;
    }
    std::uint64_t WorldId() const noexcept {
        return world_;
    }
    std::uint64_t WorldGeneration() const noexcept {
        return worldGeneration_;
    }
    friend bool operator==(PlayObjectRef a, PlayObjectRef b) noexcept {
        return a.object_ == b.object_ && a.world_ == b.world_ &&
               a.worldGeneration_ == b.worldGeneration_ && a.levelIndex_ == b.levelIndex_ &&
               a.levelGeneration_ == b.levelGeneration_;
    }
    friend bool operator!=(PlayObjectRef a, PlayObjectRef b) noexcept {
        return !(a == b);
    }

private:
    friend class Detail::PlayWorldState;
    std::uint32_t levelIndex_ = UINT32_MAX, levelGeneration_ = 0;
    ObjectRuntime::ObjectId object_{};
    std::uint64_t world_ = 0, worldGeneration_ = 0;
};
struct PlayVisual final {
    Asset::AssetId mesh{}, material{};
};
enum class PlayMeshVisualMode : std::uint8_t { None = 0, LegacyPair = 1, SectionedMesh = 2 };
enum class PlayMaterialOverrideOrigin : std::uint8_t {
    None = 0,
    MeshDefault = 1,
    ModelNode = 2,
    InstanceOverride = 3
};
struct PlayMeshSelectionToken final {
    std::uint64_t domain = 0;
    std::uint32_t index = 0;
    std::uint32_t generation = 0;
    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return domain != 0 && generation != 0;
    }
    [[nodiscard]] constexpr bool IsZero() const noexcept {
        return domain == 0 && index == 0 && generation == 0;
    }
    [[nodiscard]] constexpr bool operator==(const PlayMeshSelectionToken& o) const noexcept {
        return domain == o.domain && index == o.index && generation == o.generation;
    }
    [[nodiscard]] constexpr bool operator!=(const PlayMeshSelectionToken& o) const noexcept {
        return !(*this == o);
    }
};
struct PlayMaterialOverride final {
    Asset::MeshSlotKey key{};
    Asset::AssetId material{};
};
struct PlayMaterialOverrideBatch final {
    std::array<PlayMaterialOverride, Asset::kMaxMeshSlots> entries{};
    std::uint32_t count = 0;
};
struct PlayMaterialSlotState final {
    Asset::MeshSlotKey key{};
    Asset::AssetId baseMaterial{};
    Asset::AssetId effectiveMaterial{};
    PlayMaterialOverrideOrigin origin = PlayMaterialOverrideOrigin::None;
    bool used = false;
};
struct PlayMaterialSlotListResult final {
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    std::size_t required = 0, written = 0;
    [[nodiscard]] explicit operator bool() const noexcept {
        return static_cast<bool>(result);
    }
};
struct PlayMeshSectionsSettings final {
    Asset::AssetId mesh{};
    Asset::ContentKey meshKey{};
    std::uint32_t layoutRevision = 0;
    std::uint32_t slotCount = 0;
    std::uint32_t usedSlotMask = 0;
    std::uint32_t modelNodeMask = 0;
    std::array<Asset::MeshSlotKey, Asset::kMaxMeshSlots> slotKeys{};
    std::array<Asset::AssetId, Asset::kMaxMeshSlots> baseMaterials{};
    PlayMaterialOverrideBatch overrides{};
    bool legacySingleton = false;
};
enum class PlayVisualState : std::uint8_t {
    None,
    NotRequested,
    Loading,
    Ready,
    Failed,
    Unavailable
};
struct PlayVisualStatus final {
    PlayVisualState state = PlayVisualState::None;
    Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
    std::uint32_t stage = 0;
    std::uint64_t frame = 0, deviceEpoch = 0, surfaceGeneration = 0;
    std::uint32_t failingSlot = 0xFFFFFFFFu;
    std::uint32_t failingSection = 0xFFFFFFFFu;
    Asset::AssetId failingMaterial{};
    PlayMaterialOverrideOrigin failingOrigin = PlayMaterialOverrideOrigin::None;
};
struct PlayMeshSectionsStatus final {
    PlayMeshVisualMode mode = PlayMeshVisualMode::None;
    PlayMeshSelectionToken selection{};
    Asset::AssetId mesh{};
    Asset::ContentKey meshKey{};
    std::uint32_t layoutRevision = 0;
    std::uint32_t slotCount = 0;
    std::uint32_t usedSlotMask = 0;
    std::uint32_t modelNodeMask = 0;
    std::uint32_t instanceOverrideMask = 0;
    bool ready = false;
    PlayVisualStatus visual{};
};
struct PlaySpawnDesc final {
    Math::Transform transform = Math::Transform::Identity();
    bool updateEnabled = false, visible = true;
    PlayVisual visual{};
};
struct PlayViewpoint final {
    PlayObjectRef object{};
    float verticalFovRadians = 1.0f, nearPlane = 0.1f, farPlane = 1000.0f;
    float exposureEv100 = 13.5f;
};
struct PlayLevelDesc final {
    std::string name = "Startup";
};
struct PlayLimits final {
    std::uint32_t maxObjects = 2048, maxPendingPreparations = 2048, maxCommands = 4096;
    std::uint32_t maxTypes = 128, maxVisualTuples = 64, maxScopeSlots = 64;
    std::uint32_t maxComponents = 8192, maxComponentsPerOwner = 64;
    std::uint32_t maxLevels = 16;
    std::size_t metadataBytes = 4 * 1024 * 1024, nativeObjectBytes = 8 * 1024 * 1024,
                maxObjectBytes = 64 * 1024;
    // Counter ceilings may be lowered for deterministic saturation fixtures.
    std::uint32_t maxScopeGeneration = UINT32_MAX;
    std::uint64_t maxInvocationEpoch = UINT64_MAX;
    std::uint64_t maxCreationSequence = UINT64_MAX, maxBoundarySequence = UINT64_MAX,
                  maxOperationSequence = UINT64_MAX;
};
// Non-result fields are usable only on success. Failure never grants a borrow.
struct PlayRequestResult final {
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    PlayRequestDisposition disposition = PlayRequestDisposition::Accepted;
    explicit operator bool() const noexcept {
        return result.Succeeded();
    }
};
struct PlayCreateResult final {
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    PlayObjectRef object{};
    explicit operator bool() const noexcept {
        return result.Succeeded();
    }
};
struct PlayInspectResult final {
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    PlayObjectRef object{};
    PlayReferenceState state = PlayReferenceState::Expired;
    explicit operator bool() const noexcept {
        return result.Succeeded();
    }
};
namespace Detail {
enum class IssuerKind : std::uint8_t { Game, Owner, Component };
// Full native identities are authority; hints only accelerate exact matching.
struct IssuerIdentity final {
    IssuerKind kind = IssuerKind::Game;
    ObjectRuntime::ObjectId owner{}, component{};
    std::uint32_t ownerHint = UINT32_MAX, componentHint = UINT32_MAX;
};
// Layout-only payload, held privately by issued values. No public operation
// accepts a caller-created key. Copying a view allocates no validation state.
struct AccessKey final {
    PlayAccessArena* arena = nullptr;
    std::uint32_t slot = UINT32_MAX, generation = 0;
    std::uint64_t domain = 0, world = 0, worldGeneration = 0, epoch = 0;
    bool cleanup = false;
    IssuerIdentity issuer{};
};
}
} // namespace JetEngine::GameFramework
