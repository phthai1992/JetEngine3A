#pragma once

#include "FramePacketPool.h"
#include "FramePhase.h"
#include "IGameInstance.h"
#include "IRenderBackend.h"
#include "RenderScene.h"
#include "RuntimeDiagnostic.h"
#include "RuntimeLifecycleTypes.h"
#include "RuntimeResult.h"
#include "SceneRenderer.h"
#include "SubsystemRegistry.h"
#include "WorldContext.h"

#include <array>
#include <cstdint>
#include <optional>

namespace JetEngine::EngineRuntime {

struct FramePipelineCallbacks final {
    void* context = nullptr;
    void (*enterPhase)(void* ctx, FramePhase phase) noexcept = nullptr;
    void (*clearPhase)(void* ctx) noexcept = nullptr;
    void (*record)(void* ctx, const char* stage, Core::DiagnosticOutcome outcome,
                   const char* message, bool critical) = nullptr;
    Core::RuntimeResult (*dispatchSubsystems)(void* ctx, FramePhase phase) = nullptr;
};

// Private helper encapsulating the Extract/Render/Present/EndFrame execution
// and bounded diagnostic probe formatting for EngineRuntime (ADR-0036).
class RuntimeFramePipeline final {
public:
    [[nodiscard]] Core::RuntimeResult
    RunExtractPhase(WorldContext& worldContext, IGameInstance& gameInstance,
                    const RenderBackend::RenderSurfaceDesc& surface,
                    RenderCore::RenderScene& renderScene,
                    const FramePipelineCallbacks& cb);

    [[nodiscard]] Core::RuntimeResult
    RunRenderPresentPhase(WorldContext& worldContext, RenderBackend::IRenderBackend& backend,
                          Renderer::SceneRenderer& sceneRenderer,
                          const RenderBackend::RenderSurfaceDesc& surface,
                          RenderCore::RenderScene& renderScene,
                          Private::FramePacketPool& framePackets,
                          std::array<Private::FramePacketPool::Lease, 2>& heldPackets,
                          RuntimeSessionGeneration sessionGeneration,
                          std::uint64_t surfaceGeneration, std::uint64_t& frameIndex,
                          bool resourceProbe, IGameDiagnosticSink* diagnosticObserver,
                          const FramePipelineCallbacks& cb);

    void EmitResourceProbeIfChanged(bool resourceProbe, const Renderer::SceneRenderer& sceneRenderer,
                                    IGameDiagnosticSink& gameDiagnosticSink);

    void RecordGameDiagnostic(const char* stage, const char* message, bool critical,
                              IGameDiagnosticSink* diagnosticObserver, bool componentProbe,
                              bool meshModelProbe, std::uint64_t objectDomain,
                              RuntimeSessionGeneration sessionGeneration,
                              std::uint64_t surfaceGeneration,
                              std::optional<FramePhase> currentPhase,
                              World::WorldGeneration worldGeneration,
                              Core::DiagnosticRecorder& diagnostics,
                              const FramePipelineCallbacks& cb) noexcept;

private:
    void EmitFrameDiagnostics(const Private::FramePacketPool::Lease& packetLease,
                              const Private::FramePacketPool& framePackets,
                              const Renderer::SceneRenderer& sceneRenderer,
                              std::uint64_t frameIndex, IGameDiagnosticSink* diagnosticObserver,
                              const FramePipelineCallbacks& cb);

    void EmitChunkedProbeContext(const char* stage, const char* message, bool componentProbe,
                                 std::uint64_t objectDomain,
                                 RuntimeSessionGeneration sessionGeneration,
                                 std::uint64_t surfaceGeneration,
                                 std::optional<FramePhase> currentPhase,
                                 World::WorldGeneration worldGeneration,
                                 Core::DiagnosticRecorder& diagnostics,
                                 const FramePipelineCallbacks& cb) noexcept;

    std::uint32_t lastHeldUnclaimed_ = 0;
    std::uint32_t lastFencedUnclaimed_ = 0;
    std::uint64_t nextProbeContext_ = 1;
};

} // namespace JetEngine::EngineRuntime
