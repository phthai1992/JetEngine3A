#pragma once
// @je-contract: Docs/Architecture/Contracts/gameplay-lifecycle.md | @je-adr: 0024, 0036, 0040

#include "ApplicationLaunchDesc.h"
#include "EngineRuntimeConfig.h"
#include "GameContentStatus.h"
#include "IRenderBackend.h"
#include "InputSnapshot.h"
#include "ReloadReason.h"
#include "WorldDesc.h"

#include <cstdint>
#include <memory>

namespace JetEngine::Core {
class DiagnosticRecorder;
} // namespace JetEngine::Core

namespace JetEngine::ObjectRuntime {
class ClassRegistry;
} // namespace JetEngine::ObjectRuntime

namespace JetEngine::World {
class World;
} // namespace JetEngine::World

namespace JetEngine::EngineRuntime {
struct GameContentRetentionObservation;

// Coordinates one engine session: the play session (IGameInstance), the World
// slot, pluggable subsystems (SubsystemRegistry), frame phases, time, and calls
// into public graphics contracts.
class EngineRuntime final {
public:
    explicit EngineRuntime(EngineRuntimeConfig config);
    ~EngineRuntime();

    EngineRuntime(const EngineRuntime&) = delete;
    EngineRuntime& operator=(const EngineRuntime&) = delete;

    [[nodiscard]] Core::RuntimeResult Initialize(const Application::ApplicationLaunchDesc& launch);
    [[nodiscard]] Core::RuntimeResult LoadRenderSurface(Application::ReloadReason reason,
                                                        RenderBackend::RenderSurfaceDesc surface);
    [[nodiscard]] Core::RuntimeResult Tick(double realDeltaSeconds,
                                           const Application::InputSnapshot& input);
    [[nodiscard]] Core::RuntimeResult RenderFrame();
    [[nodiscard]] Core::RuntimeResult BeginShutdown();
    [[nodiscard]] Core::RuntimeResult UnloadRenderSurface(Application::ReloadReason reason);
    [[nodiscard]] Core::RuntimeResult FinalizeShutdown();

    // World transitions apply at the start of the next frame's WorldTransition phase.
    [[nodiscard]] Core::RuntimeResult RequestOpenWorld(World::WorldDesc desc);
    Core::RuntimeResult RequestOpenWorld(Asset::AssetId, LevelRequestReceipt&);
    Core::RuntimeResult RequestOpenLevel(Asset::AssetId, LevelRequestReceipt&);

    // Explicit owner-thread drain after uncertified content cleanup.
    Core::RuntimeResult RetryContentCleanup();
    ContentResourceStatistics ContentResources() const noexcept;
    Core::RuntimeResult ContentRetention(GameContentRetentionObservation&) const;
    Core::RuntimeResult DrainContent(std::uint64_t targetSubmission = 0, bool waitIdle = true);
    Core::RuntimeResult TrimContentCache();

    // Owner-thread value requests; effects occur only at WorldTransition.
    Core::RuntimeResult RequestLevel(std::uint32_t, LevelTarget, LevelRequestReceipt&);
    Core::RuntimeResult LevelStatus(std::uint32_t, LevelOperationStatus&) const;
    Core::RuntimeResult LevelStatus(ContentOperationId, LevelOperationStatus&) const;
    Core::RuntimeResult RequestStreamLevel(Asset::AssetId, LevelTarget, LevelRequestReceipt&);
    Core::RuntimeResult StreamLevelStatus(Asset::AssetId, LevelOperationStatus&) const;
    Core::RuntimeResult LevelDescriptor(std::uint32_t, InitialLevelDesc&,
                                        std::uint64_t& rank) const;

    [[nodiscard]] World::World* CurrentWorld() noexcept;
    [[nodiscard]] StartupStatus GetStartupStatus() const noexcept;

    [[nodiscard]] ObjectRuntime::ObjectAccess Objects() noexcept;
    [[nodiscard]] ObjectRuntime::ClassRegistry& Classes() noexcept;
    [[nodiscard]] const Application::InputSnapshot& CurrentInput() const noexcept;
    [[nodiscard]] const SubsystemRegistry* Subsystems() const noexcept;

    void SetPaused(bool paused) noexcept;
    [[nodiscard]] Core::RuntimeResult SetTimeDilation(double dilation);

    [[nodiscard]] SessionState Session() const noexcept;
    [[nodiscard]] SurfaceState Surface() const noexcept;
    [[nodiscard]] bool CanTick() const noexcept;
    [[nodiscard]] bool CanRender() const noexcept;

    [[nodiscard]] RuntimeSessionGeneration SessionGeneration() const noexcept;
    [[nodiscard]] std::uint64_t SurfaceGeneration() const noexcept;
    [[nodiscard]] std::uint64_t GameWorldId() const noexcept;
    [[nodiscard]] std::size_t LastExtractedItemCount() const noexcept;
    [[nodiscard]] std::size_t LastRenderedItemCount() const noexcept;
    [[nodiscard]] Asset::AssetServiceStats AssetStats() const noexcept;
    [[nodiscard]] std::size_t RenderContentMetadataBytes() const noexcept;
    [[nodiscard]] const Core::DiagnosticRecorder& Diagnostics() const noexcept;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace JetEngine::EngineRuntime
