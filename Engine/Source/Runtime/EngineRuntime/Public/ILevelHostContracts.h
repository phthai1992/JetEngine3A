#pragma once

#include "AssetSessionService.h"
#include "LevelTransitionTypes.h"
#include "RuntimeResult.h"

#include <array>
#include <cstdint>

namespace JetEngine::World {
class World;
} // namespace JetEngine::World

namespace JetEngine::EngineRuntime {

struct GameCleanupResult final {
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    // False retains backing ownership. A failure with true still releases
    // safely and must remain observable to the caller.
    bool releaseReady = true;
};

// Optional ISP host contract for deferred world startup, opening preflight,
// and initial level population (ADR-0036). Queried via
// IGameInstance::QueryLevelPreparationHost(); returns nullptr when unused.
class ILevelPreparationHost {
public:
    virtual ~ILevelPreparationHost() = default;

    ILevelPreparationHost(const ILevelPreparationHost&) = delete;
    ILevelPreparationHost& operator=(const ILevelPreparationHost&) = delete;
    ILevelPreparationHost(ILevelPreparationHost&&) = delete;
    ILevelPreparationHost& operator=(ILevelPreparationHost&&) = delete;

    [[nodiscard]] virtual WorldStartupPolicy StartupPolicy() const noexcept {
        return WorldStartupPolicy::Eager;
    }

    [[nodiscard]] virtual SourceBootOptions StartupContent() const noexcept {
        return {};
    }

    [[nodiscard]] virtual InitialLevelSet InitialLevels() const noexcept {
        return {};
    }

    // Opening borrows are owner-thread calls at WorldTransition, before old close.
    [[nodiscard]] virtual Core::RuntimeResult
    AdvanceOpeningPreparation(const ContentOpeningRequest&, Asset::AssetAccess,
                              LevelOperationStatus&) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Game.RootPrepare", "No opening preparation adapter.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }

    [[nodiscard]] virtual Core::RuntimeResult QueryLevelOperation(ContentOperationId,
                                                                  LevelOperationStatus&) const {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "Game.LevelStatus",
                                            "No matching operation.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }

    // Preserve the exact root/attempt through commit, cancellation, and cleanup retry.
    // False releaseReady retains provider storage and blocks reuse/native progress.
    [[nodiscard]] virtual GameCleanupResult FinishOpeningPreparation(const ContentOpeningRequest& r,
                                                                     bool committed) {
        return committed ? GameCleanupResult{} : CancelLevelPreparation(r.operation);
    }

    [[nodiscard]] virtual GameCleanupResult CancelLevelPreparation(ContentOperationId) {
        return {};
    }

    [[nodiscard]] virtual ContentMemoryStatistics ContentMemory() const noexcept {
        return {};
    }

    [[nodiscard]] virtual Core::RuntimeResult OnInitialLevelOpening(World::World&, World::LevelId,
                                                                    std::uint32_t) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Game.LevelOpening", "No initial level adapter.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }

    // Reserve every managed binding/scope before any initial constructor.
    [[nodiscard]] virtual Core::RuntimeResult
    OnInitialLevelGroups(World::World&, const std::array<World::LevelId, 16>&) {
        return Core::RuntimeResult::Success();
    }

    [[nodiscard]] virtual Core::RuntimeResult OnInitialPopulationPrepared(World::World&) {
        return Core::RuntimeResult::Success();
    }

    // After all Start callbacks and placement settlement, before atomic publication.
    [[nodiscard]] virtual Core::RuntimeResult OnInitialPopulationReady(World::World&) {
        return Core::RuntimeResult::Success();
    }

protected:
    ILevelPreparationHost() = default;
};

// Optional ISP host contract for additive/streaming level preparation, opening,
// and checked cleanup/release (ADR-0036). Queried via
// IGameInstance::QueryAdditiveLevelHost(); returns nullptr when unused.
class IAdditiveLevelHost {
public:
    virtual ~IAdditiveLevelHost() = default;

    IAdditiveLevelHost(const IAdditiveLevelHost&) = delete;
    IAdditiveLevelHost& operator=(const IAdditiveLevelHost&) = delete;
    IAdditiveLevelHost(IAdditiveLevelHost&&) = delete;
    IAdditiveLevelHost& operator=(IAdditiveLevelHost&&) = delete;

    [[nodiscard]] virtual Core::RuntimeResult AdvanceLevelPreparation(const LevelPreparationRequest&,
                                                                      Asset::AssetAccess,
                                                                      LevelOperationStatus&) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Game.LevelPrepare", "No Level preparation adapter.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }

    virtual void OnLevelAssetScope(World::LevelId, Asset::AssetAccess) {
    }

    // Additive seats are call borrows at WorldTransition. No BeginPlay/World
    // ready notification is repeated. Release is polled after native apply.
    [[nodiscard]] virtual Core::RuntimeResult OnAdditiveLevelOpening(World::World&, World::LevelId,
                                                                     std::uint32_t) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Game.LevelOpening", "No additive level adapter.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }

    [[nodiscard]] virtual Core::RuntimeResult OnAdditiveLevelReady(World::World&, World::LevelId) {
        return Core::RuntimeResult::Success();
    }

    [[nodiscard]] virtual GameCleanupResult OnLevelClosingChecked(World::World&, World::LevelId,
                                                                  bool) {
        return {Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                             "Game.LevelClosing", "No Level cleanup adapter.",
                                             Core::RuntimeResultSeverity::Recoverable),
                false};
    }

    [[nodiscard]] virtual GameCleanupResult OnLevelReleaseChecked(World::World&, World::LevelId) {
        return {};
    }

protected:
    IAdditiveLevelHost() = default;
};

} // namespace JetEngine::EngineRuntime
