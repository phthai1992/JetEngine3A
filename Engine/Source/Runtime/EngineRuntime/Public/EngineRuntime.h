#pragma once

#include "ApplicationLaunchDesc.h"
#include "BuildConfig.h"
#include "ClassRegistry.h"
#include "FramePhase.h"
#include "IGameInstance.h"
#include "IGameInstanceSource.h"
#include "IRenderBackend.h"
#include "InputSnapshot.h"
#include "ObjectTable.h"
#include "ProjectContent.h"
#include "ReloadReason.h"
#include "RuntimeDiagnostic.h"
#include "RuntimeFailure.h"
#include "RuntimeLifecycleTypes.h"
#include "RuntimeResult.h"
#include "World.h"
#include "WorldDesc.h"

#include <cstdint>
#include <memory>

namespace JetEngine::EngineRuntime {
struct GameContentRetentionObservation;

// Coordinates one engine session: the play session (IGameInstance), the World
// slot, frame phases, time, and calls into public graphics contracts. The
// private application host owns this object and the referenced graphics
// device, both on the main thread. The play session is created by the project
// factory and owned until FinalizeShutdown; it survives every World this
// engine session opens.
class EngineRuntime final {
public:
    EngineRuntime(RenderBackend::IRenderBackend& renderBackend, GameInstanceFactory gameFactory,
                  RuntimeSessionGeneration sessionGeneration,
                  RuntimeFailureInjection failureInjection = RuntimeFailureInjection{},
                  Asset::IAssetByteSource* bytes = nullptr,
                  const Asset::ProjectContentDesc* content = nullptr,
                  Asset::ProjectContentLimits contentLimits = {},
                  IGameDiagnosticSink* diagnosticObserver = nullptr,
                  std::uint32_t preparationWorkers = 0);
    // Borrowed application source must outlive this Runtime and supported
    // source-owned view uses. Exactly one creation path is selected.
    EngineRuntime(RenderBackend::IRenderBackend& renderBackend, IGameInstanceSource& source,
                  RuntimeSessionGeneration sessionGeneration,
                  RuntimeFailureInjection failureInjection = RuntimeFailureInjection{},
                  Asset::IAssetByteSource* bytes = nullptr,
                  const Asset::ProjectContentDesc* content = nullptr,
                  Asset::ProjectContentLimits contentLimits = {},
                  IGameDiagnosticSink* diagnosticObserver = nullptr,
                  std::uint32_t preparationWorkers = 0);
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

    // World -- the new operation. A request never applies immediately; it is
    // applied at the start of the next frame's WorldTransition phase. A second
    // request recorded before the pending one is applied replaces it.
    [[nodiscard]] Core::RuntimeResult RequestOpenWorld(World::WorldDesc desc);
    Core::RuntimeResult RequestOpenWorld(Asset::AssetId, LevelRequestReceipt&);
    // Explicit deferred Level-root opt-in; restarts even the current main asset.
    // Only the sequencer creates/closes Worlds. No Framework schema is decoded.
    Core::RuntimeResult RequestOpenLevel(Asset::AssetId, LevelRequestReceipt&);
    // Explicit owner-thread drain after uncertified content cleanup. Ordinary
    // Tick/Render remain blocked until this certifies all retained ownership.
    Core::RuntimeResult RetryContentCleanup();
    ContentResourceStatistics ContentResources() const noexcept;
    Core::RuntimeResult ContentRetention(GameContentRetentionObservation&) const;
    Core::RuntimeResult DrainContent(std::uint64_t targetSubmission = 0, bool waitIdle = true);
    Core::RuntimeResult TrimContentCache();
    // Owner-thread value requests; effects occur only at WorldTransition.
    Core::RuntimeResult RequestLevel(std::uint32_t, LevelTarget, LevelRequestReceipt&);
    Core::RuntimeResult LevelStatus(std::uint32_t, LevelOperationStatus&) const;
    Core::RuntimeResult LevelStatus(ContentOperationId, LevelOperationStatus&) const;
    // Owner-thread Level-root seats. AssetIds admit bounded slots; descriptors
    // and ranks are copied observations without native apply authority.
    Core::RuntimeResult RequestStreamLevel(Asset::AssetId, LevelTarget, LevelRequestReceipt&);
    Core::RuntimeResult StreamLevelStatus(Asset::AssetId, LevelOperationStatus&) const;
    Core::RuntimeResult LevelDescriptor(std::uint32_t, InitialLevelDesc&,
                                        std::uint64_t& rank) const;
    // Null between worlds and before the first successful open.
    [[nodiscard]] World::World* CurrentWorld() noexcept;
    // Copied owner-thread startup observation. Initialize success in Deferred
    // mode means session services initialized; Ready requires published data.
    [[nodiscard]] StartupStatus GetStartupStatus() const noexcept;

    // Restricted session-bound object access (ADR0012). The sequencer alone
    // retains ownership/control. Creation, resolution, requests and counts are
    // available; apply/unregister and capability factories are unavailable.
    [[nodiscard]] ObjectRuntime::ObjectAccess Objects() noexcept;
    [[nodiscard]] ObjectRuntime::ClassRegistry& Classes() noexcept;

    // The input sample committed for the frame currently executing.
    //
    // **Owned by the session**, for the session's whole life, and **borrowed**
    // by every reader. The reference is valid for the frame that committed it
    // and must never be retained past that frame -- the storage is reused by
    // the next frame's commitment. The value is a copyable scalar aggregate,
    // so a reader that needs it longer copies it. **Frame thread only**: the
    // input path has no thread affinity of its own and no synchronization
    // (contract C11).
    //
    // The sample is assigned by value during FramePhase::Input, before any
    // game update for that frame, so every reader in one frame -- the game's
    // update, its viewpoint question, and anything else the session asks --
    // observes identical values (FR-008, FR-009, contract C10). Before the
    // first commitment, and in a session that has never ticked, this is the
    // default snapshot: nothing held, no edges, zero deltas, sequence zero.
    // It is never uninitialized (contract C12).
    //
    // The engine interprets none of it. The sequence is the producer's; the
    // engine neither invents nor advances one, so a repeated sample is
    // recognisable as a repeat by that number alone (contract C15).
    [[nodiscard]] const Application::InputSnapshot& CurrentInput() const noexcept;

    // Time control. Affects only the scaled delta (FrameTime::deltaSeconds);
    // FrameTime::realDeltaSeconds is never affected by either control.
    void SetPaused(bool paused) noexcept;
    // Reject non-finite values with unchanged state; finite negatives clamp to
    // zero. Tick validates the effective product before committing a frame.
    [[nodiscard]] Core::RuntimeResult SetTimeDilation(double dilation);

    [[nodiscard]] SessionState Session() const noexcept;
    [[nodiscard]] SurfaceState Surface() const noexcept;
    [[nodiscard]] bool CanTick() const noexcept;
    [[nodiscard]] bool CanRender() const noexcept;

    [[nodiscard]] RuntimeSessionGeneration SessionGeneration() const noexcept;
    [[nodiscard]] std::uint64_t SurfaceGeneration() const noexcept;
    // The identity of the current World, or 0 when no World is open.
    [[nodiscard]] std::uint64_t GameWorldId() const noexcept;
    // Last same-frame extraction count, retained as a scalar diagnostic only.
    // Loading assets remain counted even when they cannot yet be rendered.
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
