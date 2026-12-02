#pragma once

#include "AssetSessionService.h"
#include "IGameInstance.h"
#include "IGameInstanceSource.h"
#include "LevelTransitionTypes.h"
#include "ObjectTable.h"
#include "ProjectContent.h"
#include "RuntimeDiagnostic.h"
#include "RuntimeLifecycleTypes.h"
#include "RuntimeResult.h"
#include "WorldContext.h"
#include "WorldDesc.h"

#include <cstdint>
#include <optional>

namespace JetEngine::EngineRuntime {

// Non-owning diagnostic callback sink for RuntimeLevelCoordinator (zero heap allocation).
struct LevelCoordinatorDiagnostics final {
    void* context = nullptr;
    void (*record)(void* ctx, const char* stage, Core::DiagnosticOutcome outcome,
                   const char* message, bool critical) = nullptr;
    void (*rememberCleanupFailure)(void* ctx, const Core::RuntimeResult& failure) = nullptr;

    void Record(const char* stage, Core::DiagnosticOutcome outcome = Core::DiagnosticOutcome::Success,
                const char* message = nullptr, bool critical = false) const {
        if (record != nullptr) {
            record(context, stage, outcome, message, critical);
        }
    }
    void RememberCleanupFailure(const Core::RuntimeResult& failure) const {
        if (rememberCleanupFailure != nullptr) {
            rememberCleanupFailure(context, failure);
        }
    }
};

// Private coordinator for world/level request sequencing, deferred startup,
// opening preflight, and additive level queries (ADR-0036).
class RuntimeLevelCoordinator final {
public:
    void ConfigureDeferredMode(IGameInstance& gameInstance, const IGameInstanceSource* source) noexcept;
    [[nodiscard]] Core::RuntimeResult InitializeDeferredStartup(IGameInstance& gameInstance,
                                                                const IGameInstanceSource* source,
                                                                WorldContext& worldContext);
    void MarkEagerReady() noexcept {
        startup_.state = StartupState::Ready;
    }

    [[nodiscard]] Core::RuntimeResult RequestOpenWorld(World::WorldDesc desc,
                                                       WorldContext& worldContext);

    [[nodiscard]] Core::RuntimeResult
    RequestOpenContent(ContentRootKind kind, Asset::AssetId id, LevelRequestReceipt& out,
                       SessionState sessionState, WorldContext& worldContext,
                       const Asset::ProjectContentDesc* startupContent);

    [[nodiscard]] GameCleanupResult FinishWorldAttempt(bool committed, IGameInstance& gameInstance,
                                                       Asset::AssetSessionService* assets);

    [[nodiscard]] Core::RuntimeResult
    StepWorldTransition(IGameInstance& gameInstance, WorldContext& worldContext,
                        Asset::AssetSessionService* assets,
                        const Asset::ProjectContentDesc* startupContent,
                        ObjectRuntime::ObjectTable& objectTable,
                        const LevelCoordinatorDiagnostics& diag);

    [[nodiscard]] Core::RuntimeResult
    CancelShutdownPreparations(IGameInstance* gameInstance, WorldContext& worldContext,
                               Asset::AssetSessionService* assets);

    [[nodiscard]] Core::RuntimeResult
    FinishRetainedPreparationOnRetry(IGameInstance& gameInstance, WorldContext& worldContext,
                                     Asset::AssetSessionService* assets);

    [[nodiscard]] Core::RuntimeResult RequestLevel(std::uint32_t slot, LevelTarget target,
                                                   LevelRequestReceipt& out,
                                                   SessionState sessionState,
                                                   WorldContext& worldContext);
    [[nodiscard]] Core::RuntimeResult LevelStatus(std::uint32_t slot, LevelOperationStatus& out,
                                                  const WorldContext& worldContext) const;
    [[nodiscard]] Core::RuntimeResult LevelStatus(ContentOperationId id, LevelOperationStatus& out,
                                                  const WorldContext& worldContext) const;

    [[nodiscard]] Core::RuntimeResult
    ValidateStreamAsset(Asset::AssetId asset,
                        const Asset::ProjectContentDesc* startupContent) const;
    [[nodiscard]] Core::RuntimeResult
    RequestStreamLevel(Asset::AssetId asset, LevelTarget target, LevelRequestReceipt& out,
                       SessionState sessionState, WorldContext& worldContext,
                       const Asset::ProjectContentDesc* startupContent);
    [[nodiscard]] Core::RuntimeResult
    StreamLevelStatus(Asset::AssetId asset, LevelOperationStatus& out,
                      const WorldContext& worldContext,
                      const Asset::ProjectContentDesc* startupContent) const;
    [[nodiscard]] Core::RuntimeResult LevelDescriptor(std::uint32_t slot, InitialLevelDesc& out,
                                                      std::uint64_t& rank,
                                                      const WorldContext& worldContext) const;

    [[nodiscard]] StartupStatus GetStartupStatus() const noexcept {
        return startup_;
    }
    [[nodiscard]] bool IsDeferred() const noexcept {
        return deferred_;
    }
    [[nodiscard]] bool HasRetainedPreparation() const noexcept {
        return worldPreparationRetained_;
    }

private:
    [[nodiscard]] Core::RuntimeResult
    AdvanceStartup(IGameInstance& gameInstance, WorldContext& worldContext,
                   Asset::AssetSessionService* assets,
                   const Asset::ProjectContentDesc* startupContent,
                   ObjectRuntime::ObjectTable& objectTable,
                   const LevelCoordinatorDiagnostics& diag);

    static Core::RuntimeResult Invalid(const char* stage, const char* expected);

    bool deferred_ = false;
    StartupStatus startup_{};
    ContentOpeningRequest startupRequest_{};
    std::optional<ContentOpeningRequest> worldDesired_;
    std::optional<ContentOpeningRequest> candidateWorld_;
    Asset::AssetScope worldPrepareScope_{};
    bool worldPreparationRetained_ = false;
    bool worldFinishCommitted_ = false;
    std::uint64_t candidateWorldCommit_ = 0;
};

} // namespace JetEngine::EngineRuntime
