#pragma once

#include "AssetSessionService.h"
#include "BoundedWorkExecutor.h"
#include "FramePacketPool.h"
#include "GameContentStatus.h"
#include "IGameInstance.h"
#include "IRenderBackend.h"
#include "ProjectContent.h"
#include "RuntimeLifecycleTypes.h"
#include "RuntimeResult.h"
#include "SceneRenderer.h"
#include "WorldContext.h"

#include <array>
#include <cstdint>
#include <memory>
#include <thread>

namespace JetEngine::EngineRuntime {

struct RuntimeContentStateView final {
    RuntimeSessionGeneration sessionGeneration = 0;
    SessionState sessionState = SessionState::Constructed;
    SurfaceState surfaceState = SurfaceState::None;
    bool graphicsInitialized = false;
    bool sceneRendererLoaded = false;
    bool shutdownBeginReady = false;
};

// Private coordinator for AssetSessionService, GPU content retention,
// drain/trim, bounded preparation workers, and mesh-selection tickets (ADR-0036).
class RuntimeContentCoordinator final {
public:
    RuntimeContentCoordinator(Asset::IAssetByteSource* bytes,
                              const Asset::ProjectContentDesc* startupContent,
                              Asset::ProjectContentLimits contentLimits,
                              RuntimeSessionGeneration sessionGeneration,
                              std::uint32_t preparationWorkers);

    [[nodiscard]] Core::RuntimeResult ValidateStartupInputs() const;
    [[nodiscard]] Core::RuntimeResult InitializeAssets(RuntimeSessionGeneration sessionGeneration,
                                                       WorldContext& worldContext,
                                                       Renderer::SceneRenderer& sceneRenderer);
    void BeginShutdownAssets() noexcept;
    [[nodiscard]] Core::RuntimeResult DrainAssets();
    [[nodiscard]] Core::RuntimeResult ShutdownAssets(WorldContext& worldContext,
                                                     Renderer::SceneRenderer& sceneRenderer);

    [[nodiscard]] Core::RuntimeResult PrepareAssets();
    void PrepareWorld(WorldContext& worldContext);

    [[nodiscard]] ContentResourceStatistics
    ContentResources(const IGameInstance* gameInstance,
                     const Renderer::SceneRenderer& sceneRenderer,
                     RenderBackend::IRenderBackend* backend,
                     const std::array<Private::FramePacketPool::Lease, 2>& heldPackets) const noexcept;

    [[nodiscard]] Core::RuntimeResult
    ContentRetention(GameContentRetentionObservation& out,
                     const RuntimeContentStateView& state,
                     const Renderer::SceneRenderer& sceneRenderer,
                     RenderBackend::IRenderBackend* backend,
                     const std::array<Private::FramePacketPool::Lease, 2>& heldPackets) const;

    [[nodiscard]] Core::RuntimeResult
    DrainContent(std::uint64_t targetSubmission, bool waitIdle, bool graphicsInitialized,
                 Private::FramePacketPool& framePackets,
                 std::array<Private::FramePacketPool::Lease, 2>& heldPackets,
                 Renderer::SceneRenderer& sceneRenderer, RenderBackend::IRenderBackend* backend);

    [[nodiscard]] Core::RuntimeResult
    TrimContentCache(Private::FramePacketPool& framePackets,
                     std::array<Private::FramePacketPool::Lease, 2>& heldPackets,
                     Renderer::SceneRenderer& sceneRenderer);

    [[nodiscard]] Core::RuntimeResult QueryVisual(const GameVisualQuery& query,
                                                  GameVisualObservation& output,
                                                  const RuntimeContentStateView& state,
                                                  const WorldContext& worldContext,
                                                  Renderer::SceneRenderer& sceneRenderer,
                                                  RenderBackend::IRenderBackend* backend);

    [[nodiscard]] Core::RuntimeResult ReserveSelection(const GameMeshSelectionRequest& req,
                                                       RenderCore::RenderSelectionId& outSel,
                                                       GameMeshSelectionTicket& outTicket,
                                                       const RuntimeContentStateView& state,
                                                       const WorldContext& worldContext,
                                                       Renderer::SceneRenderer& sceneRenderer,
                                                       RenderBackend::IRenderBackend* backend);

    [[nodiscard]] Core::RuntimeResult CommitSelection(GameMeshSelectionTicket ticket,
                                                      const RuntimeContentStateView& state,
                                                      const WorldContext& worldContext,
                                                      Renderer::SceneRenderer& sceneRenderer);

    [[nodiscard]] Core::RuntimeResult CancelSelection(GameMeshSelectionTicket ticket,
                                                      const RuntimeContentStateView& state,
                                                      Renderer::SceneRenderer& sceneRenderer);

    [[nodiscard]] Core::RuntimeResult ReleaseSelection(Asset::AssetScope scope,
                                                       RenderCore::RenderSelectionId id,
                                                       const RuntimeContentStateView& state,
                                                       const WorldContext& worldContext,
                                                       Renderer::SceneRenderer& sceneRenderer);

    [[nodiscard]] Core::RuntimeResult ReacquireSelection(Asset::AssetScope scope,
                                                         RenderCore::RenderSelectionId id,
                                                         GameMeshSelectionTicket& outTicket,
                                                         const RuntimeContentStateView& state,
                                                         const WorldContext& worldContext,
                                                         Renderer::SceneRenderer& sceneRenderer,
                                                         RenderBackend::IRenderBackend* backend);

    [[nodiscard]] Core::RuntimeResult QuerySelection(const GameVisualQuery& query,
                                                     GameVisualObservation& output,
                                                     const RuntimeContentStateView& state,
                                                     const WorldContext& worldContext,
                                                     const Renderer::SceneRenderer& sceneRenderer,
                                                     RenderBackend::IRenderBackend* backend) const;

    void ClearSelectionTickets() noexcept {
        selectionTickets_ = {};
    }

    [[nodiscard]] Asset::AssetSessionService* Assets() noexcept {
        return assets_.get();
    }
    [[nodiscard]] const Asset::AssetSessionService* Assets() const noexcept {
        return assets_.get();
    }
    [[nodiscard]] Asset::AssetAccess SessionAccess() const noexcept {
        return assets_ ? assets_->Access(sessionAssets_) : Asset::AssetAccess{};
    }
    [[nodiscard]] Asset::ProjectContentLoader* ContentLoader() noexcept {
        return contentLoader_.get();
    }
    [[nodiscard]] const Asset::ProjectContentDesc* StartupContent() const noexcept {
        return startupContent_;
    }
    [[nodiscard]] Asset::AssetServiceStats AssetStats() const noexcept {
        return assets_ ? assets_->Stats() : Asset::AssetServiceStats{};
    }

private:
    struct SelectionTicketSlot final {
        bool active = false;
        std::uint32_t generation = 0;
        Asset::AssetScope scope{};
        RenderCore::GpuSelectionTicket gpu{};
    };

    void PurgeClosedSelectionTickets(const WorldContext& worldContext,
                                     Renderer::SceneRenderer& sceneRenderer) noexcept;

    std::unique_ptr<Asset::ProjectContentLoader> contentLoader_;
    Asset::IAssetByteSource* byteSource_ = nullptr;
    const Asset::ProjectContentDesc* startupContent_ = nullptr;
    Asset::ProjectContentLimits contentLimits_{};
    std::unique_ptr<Asset::AssetSessionService> assets_;
    Asset::AssetScope sessionAssets_{};
    std::uint32_t preparationWorkers_ = 0;
    Private::BoundedWorkExecutor preparationExecutor_;
    std::array<SelectionTicketSlot, 64> selectionTickets_{};
    std::uint32_t nextSelectionTicketGen_ = 1;
    const std::thread::id visualThread_ = std::this_thread::get_id();
};

} // namespace JetEngine::EngineRuntime
