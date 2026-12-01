#pragma once
#include "AssetId.h"
#include "LevelId.h"
#include "RuntimeResult.h"
namespace JetEngine::Asset {
struct ProjectContentDesc;
}
namespace JetEngine::EngineRuntime {
enum class WorldStartupPolicy : std::uint8_t { Eager, Deferred };
enum class ContentRootKind : std::uint8_t { WorldDocument, LevelDocument };
enum class ContentOperationKind : std::uint8_t {
    Unknown,
    OpenWorld,
    OpenLevel,
    LoadStreamLevel,
    PreloadStreamLevel,
    UnloadStreamLevel
};
// Explicit asset roles, never an authored World identity fabricated from a Level.
inline bool ValidContentRoot(ContentRootKind kind, Asset::AssetId world,
                             Asset::AssetId level) noexcept {
    return kind == ContentRootKind::WorldDocument   ? (world.IsValid() && !level.IsValid())
           : kind == ContentRootKind::LevelDocument ? (level.IsValid() && !world.IsValid())
                                                    : false;
}
enum class StartupState : std::uint8_t { Preparing, Ready, Failed };
enum class LevelActualState : std::uint8_t {
    Unloaded,
    Loading,
    Loaded,
    Activating,
    Active,
    Unloading,
    Failed
};
enum class LevelTarget : std::uint8_t { Unloaded, Loaded, Active };
enum class ContentOperationState : std::uint8_t { Queued, Running, Succeeded, Failed, Cancelled };
// Non-owning values, qualified by the session/open attempt and declared slot.
// They never expose apply/close authority and never wrap/rebind after eviction.
struct ContentOperationId {
    std::uint64_t domain = 0, world = 0, attempt = 0;
    std::uint32_t slot = UINT32_MAX, generation = 0;
    bool IsValid() const noexcept {
        return domain && attempt && generation;
    }
    friend bool operator==(ContentOperationId a, ContentOperationId b) noexcept {
        return a.domain == b.domain && a.world == b.world && a.attempt == b.attempt &&
               a.slot == b.slot && a.generation == b.generation;
    }
    friend bool operator!=(ContentOperationId a, ContentOperationId b) noexcept {
        return !(a == b);
    }
};
enum class LevelRequestDisposition : std::uint8_t { Accepted, Coalesced, AlreadyAtTarget };
struct LevelRequestReceipt {
    ContentOperationId operation{};
    LevelRequestDisposition disposition = LevelRequestDisposition::Accepted;
};
struct LevelOperationStatus {
    ContentOperationId operation{};
    LevelActualState actual = LevelActualState::Unloaded;
    LevelTarget target = LevelTarget::Unloaded;
    ContentOperationState state = ContentOperationState::Queued;
    Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
    std::array<char, 49> stage{};
    std::uint64_t elapsedMicroseconds = 0;
    ContentOperationKind kind = ContentOperationKind::Unknown;
    Asset::AssetId asset{};
};
struct LevelPreparationRequest {
    ContentOperationId operation{};
    Asset::AssetId world{}, level{};
    LevelTarget target = LevelTarget::Active;
    ContentRootKind rootKind = ContentRootKind::WorldDocument;
};
// Copied owner-thread opening qualification. No plan/provider/World pointers;
// a provider retains its own charged storage until Finish acknowledges release.
struct ContentOpeningRequest {
    ContentOperationId operation{};
    Asset::AssetId world{}, level{};
    ContentRootKind rootKind = ContentRootKind::WorldDocument;
    bool IsValid() const noexcept {
        return operation.IsValid() && !operation.world && ValidContentRoot(rootKind, world, level);
    }
};
struct SourceResourceRequirements {
    std::uint64_t planBytes = 0;
};
struct SourceBootOptions {
    Asset::AssetId world{};
    WorldStartupPolicy policy = WorldStartupPolicy::Eager;
    const Asset::ProjectContentDesc* catalog = nullptr;
    bool resourceProbe = false;
    ContentRootKind rootKind = ContentRootKind::WorldDocument;
    Asset::AssetId level{};
    bool componentProbe = false;
    bool meshModelProbe = false;
    bool HasValidRoot() const noexcept {
        return ValidContentRoot(rootKind, world, level);
    }
};
struct ContentMemoryStatistics {
    std::uint64_t planCurrent = 0, planPeak = 0, planReserved = 0, nativeRequested = 0,
                  nativeReserved = 0, frameworkMetadata = 0;
    std::uint32_t retainedOwners = 0;
};
struct ContentResourceStatistics {
    ContentMemoryStatistics memory{};
    std::uint64_t gpuAllocated = 0, gpuRetiring = 0, submitted = 0, completed = 0, cpuAllocated = 0;
    std::uint32_t tuples = 0, meshes = 0, materials = 0, textures = 0, claims = 0, scopes = 0,
                  demands = 0, requests = 0, pending = 0, heldPackets = 0;
};
inline Core::RuntimeResult ValidateContentMemory(const ContentMemoryStatistics& s) {
    return s.planCurrent <= s.planReserved && s.planReserved <= 4ULL * 1024 * 1024 &&
                   s.planPeak <= 4ULL * 1024 * 1024 && s.retainedOwners <= 4 &&
                   s.nativeRequested <= 8ULL * 1024 * 1024 &&
                   s.nativeReserved <= 8ULL * 1024 * 1024 &&
                   s.frameworkMetadata <= 4ULL * 1024 * 1024
               ? Core::RuntimeResult::Success()
               : Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded,
                                              "Content.Reservation",
                                              "Aggregate content reservation exceeded.",
                                              Core::RuntimeResultSeverity::Recoverable);
}
struct InitialLevelDesc {
    std::array<char, 65> key{};
    Asset::AssetId asset{};
    bool required = false;
};
struct InitialLevelSet {
    std::array<InitialLevelDesc, 16> levels{};
    std::uint32_t count = 0;
};
struct StartupStatus {
    StartupState state = StartupState::Preparing;
    Asset::AssetId world{};
    Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
    Asset::AssetId level{};
    ContentRootKind rootKind = ContentRootKind::WorldDocument;
};
}
