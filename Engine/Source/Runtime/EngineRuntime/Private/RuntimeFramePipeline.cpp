#include "RuntimeFramePipeline.h"

#include "RenderSceneBuilder.h"
#include "ViewMatrices.h"
#include "World.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

namespace JetEngine::EngineRuntime {

Core::RuntimeResult RuntimeFramePipeline::RunExtractPhase(
    WorldContext& worldContext, IGameInstance& gameInstance,
    const RenderBackend::RenderSurfaceDesc& surface, RenderCore::RenderScene& renderScene,
    const FramePipelineCallbacks& cb) {
    cb.enterPhase(cb.context, FramePhase::Extract);
    {
        RenderCore::RenderSceneBuilder builder(renderScene);
        builder.Begin();
        renderScene.scope = worldContext.AssetScope();
        if (const World::World* world = worldContext.CurrentWorld()) {
            const ViewpointDesc viewpoint = gameInstance.CurrentViewpoint();
            cb.record(cb.context, "Game.CurrentViewpoint", Core::DiagnosticOutcome::Success,
                      nullptr, false);
            Math::Mat4 viewpointWorld = Math::Mat4::Identity();
            if (surface.HasDrawableExtent() &&
                world->GetWorldMatrix(viewpoint.entity, viewpointWorld)) {
                RenderCore::RenderView view{};
                auto viewResult = RenderCore::TryMakeViewFromWorld(viewpointWorld, view.view);
                auto projectionResult = RenderCore::TryMakePerspective(
                    viewpoint.verticalFovRadians,
                    static_cast<float>(surface.width) / static_cast<float>(surface.height),
                    viewpoint.nearPlane, viewpoint.farPlane, view.projection);
                if (!viewResult || !projectionResult) {
                    cb.record(cb.context, "Extract.InvalidView", Core::DiagnosticOutcome::Skipped,
                              "Viewpoint failed numerical validation (NV1).", false);
                } else {
                    view.exposureEv100 = viewpoint.exposureEv100;
                    builder.SetView(view);
                    builder.SetContentScopes(worldContext.ContentScopes());
                    world->ExtractRenderScene(builder);
                    cb.record(cb.context, "World.ExtractRenderScene",
                              Core::DiagnosticOutcome::Success, nullptr, false);
                    if (builder.DroppedCount()) {
                        cb.clearPhase(cb.context);
                        return Core::RuntimeResult::Failure(
                            Core::RuntimeResultCode::CapacityExceeded, "Extract.Scene",
                            "Snapshot allocation failed; partial scene rejected.",
                            Core::RuntimeResultSeverity::Recoverable);
                    }
                    char dropMessage[64] = {};
                    (void)std::snprintf(dropMessage, sizeof(dropMessage),
                                        "droppedItems=%llu;itemCount=%llu",
                                        static_cast<unsigned long long>(builder.DroppedCount()),
                                        static_cast<unsigned long long>(builder.ItemCount()));
                    cb.record(cb.context, "Extract.DroppedItems", Core::DiagnosticOutcome::Success,
                              dropMessage, false);
                }
            }
        }
    }
    cb.record(cb.context, "Extract", Core::DiagnosticOutcome::Success, nullptr, false);
    if (auto r = cb.dispatchSubsystems(cb.context, FramePhase::Extract); !r) {
        cb.clearPhase(cb.context);
        return r;
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult RuntimeFramePipeline::RunRenderPresentPhase(
    WorldContext& worldContext, RenderBackend::IRenderBackend& backend,
    Renderer::SceneRenderer& sceneRenderer, const RenderBackend::RenderSurfaceDesc& surface,
    RenderCore::RenderScene& renderScene, Private::FramePacketPool& framePackets,
    std::array<Private::FramePacketPool::Lease, 2>& heldPackets,
    RuntimeSessionGeneration sessionGeneration, std::uint64_t surfaceGeneration,
    std::uint64_t& frameIndex, bool resourceProbe, IGameDiagnosticSink* diagnosticObserver,
    const FramePipelineCallbacks& cb) {
    cb.enterPhase(cb.context, FramePhase::Render);
    if (resourceProbe)
        heldPackets[frameIndex % 2].Reset();
    framePackets.CollectReturned();
    RenderCore::ContentPin resourcePins;
    auto pinResult = sceneRenderer.PinFrame(renderScene, resourcePins, frameIndex);
    if (!pinResult) {
        if (pinResult.Code() == Core::RuntimeResultCode::Unsupported) {
            RenderBackend::RenderFrameView emptyView{};
            emptyView.view = renderScene.view.view;
            emptyView.projection = renderScene.view.projection;
            emptyView.viewportWidth = surface.width;
            emptyView.viewportHeight = surface.height;
            emptyView.surfaceGeneration = surfaceGeneration;
            emptyView.frameNumber = frameIndex;
            emptyView.deviceEpoch = backend.Device().DeviceEpoch();
            std::uint64_t ignoredSerial = 0;
            RenderBackend::RenderSceneSubmission probeSubmission{};
            probeSubmission.view = emptyView;
            const auto probe = backend.Submitter().SubmitScene(probeSubmission, ignoredSerial);
            if (probe.status == RenderBackend::SubmitStatus::Skipped) {
                cb.enterPhase(cb.context, FramePhase::Present);
                cb.record(cb.context, "FrameAcquire.Skipped", Core::DiagnosticOutcome::Skipped,
                          nullptr, false);
                cb.clearPhase(cb.context);
                return Core::RuntimeResult::Success();
            }
            if (probe.status == RenderBackend::SubmitStatus::Failed) {
                cb.clearPhase(cb.context);
                return probe.result;
            }
        }
        cb.clearPhase(cb.context);
        return pinResult;
    }
    if (!framePackets.Publish(
            renderScene, sessionGeneration,
            worldContext.CurrentWorld() ? worldContext.CurrentWorld()->Generation() : 0, frameIndex,
            std::move(resourcePins), surfaceGeneration)) {
        if (framePackets.LastFailure() ==
            Private::FramePacketPool::PublishFailure::CapacityExceeded) {
            cb.clearPhase(cb.context);
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::CapacityExceeded, "FramePublication.Capacity",
                "Packet reservation exceeded.", Core::RuntimeResultSeverity::Recoverable);
        }
        cb.record(cb.context, "FramePublication.Backpressure", Core::DiagnosticOutcome::Skipped,
                  nullptr, false);
        cb.clearPhase(cb.context);
        return Core::RuntimeResult::Success();
    }
    auto packetLease = framePackets.Acquire();
    if (!packetLease) {
        cb.clearPhase(cb.context);
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "FramePublication.Acquire",
                                            "Published packet unavailable.");
    }
    if (packetLease.Surface() != surfaceGeneration) {
        cb.clearPhase(cb.context);
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::InvalidTransition, "FramePublication.SurfaceEpoch",
            "Surface changed before consumption.", Core::RuntimeResultSeverity::Recoverable);
    }
    std::uint64_t submissionSerial = 0;
    const auto submit =
        sceneRenderer.Render(packetLease.Scene(), frameIndex, submissionSerial, packetLease.Pins());
    if (submit.status == RenderBackend::SubmitStatus::Skipped) {
        cb.enterPhase(cb.context, FramePhase::Present);
        cb.record(cb.context, "FrameAcquire.Skipped", Core::DiagnosticOutcome::Skipped, nullptr,
                  false);
        cb.clearPhase(cb.context);
        return Core::RuntimeResult::Success();
    }
    if (submit.status != RenderBackend::SubmitStatus::Submitted) {
        cb.clearPhase(cb.context);
        return submit.result;
    }
    cb.record(cb.context, "SceneRenderer.RenderFrame", Core::DiagnosticOutcome::Success, nullptr,
              false);
    if (auto r = cb.dispatchSubsystems(cb.context, FramePhase::Render); !r) {
        cb.clearPhase(cb.context);
        return r;
    }

    cb.enterPhase(cb.context, FramePhase::Present);
    if (packetLease.Pins() && submissionSerial) {
        if (auto pinned = sceneRenderer.Submitted(packetLease.Pins(), submissionSerial); !pinned) {
            cb.clearPhase(cb.context);
            return pinned;
        }
    }
    cb.record(cb.context, "Present", Core::DiagnosticOutcome::Success, nullptr, false);
    EmitFrameDiagnostics(packetLease, framePackets, sceneRenderer, frameIndex, diagnosticObserver,
                         cb);
    if (resourceProbe)
        heldPackets[frameIndex % 2] = std::move(packetLease);
    ++frameIndex;
    if (auto r = cb.dispatchSubsystems(cb.context, FramePhase::Present); !r) {
        cb.clearPhase(cb.context);
        return r;
    }

    cb.enterPhase(cb.context, FramePhase::EndFrame);
    cb.record(cb.context, "EndFrame", Core::DiagnosticOutcome::Success, nullptr, false);
    if (auto r = cb.dispatchSubsystems(cb.context, FramePhase::EndFrame); !r) {
        cb.clearPhase(cb.context);
        return r;
    }
    cb.clearPhase(cb.context);
    return Core::RuntimeResult::Success();
}

void RuntimeFramePipeline::EmitFrameDiagnostics(
    const Private::FramePacketPool::Lease& packetLease,
    const Private::FramePacketPool& framePackets, const Renderer::SceneRenderer& sceneRenderer,
    std::uint64_t frameIndex, IGameDiagnosticSink* diagnosticObserver,
    const FramePipelineCallbacks& cb) {
    if (frameIndex % 120 == 0) {
        char packetMessage[96] = {};
        (void)std::snprintf(packetMessage, sizeof(packetMessage),
                            "age_us=%llu;backpressure=%llu;bytes=%llu",
                            static_cast<unsigned long long>(packetLease.AgeMicroseconds()),
                            static_cast<unsigned long long>(framePackets.Backpressure()),
                            static_cast<unsigned long long>(framePackets.StorageBytes()));
        cb.record(cb.context, "FramePublication", Core::DiagnosticOutcome::Success, packetMessage,
                  false);
        if (diagnosticObserver)
            diagnosticObserver->Record("FramePublication", packetMessage);
    }
    const auto contentStats = sceneRenderer.LastContentStats();
    char contentMessage[160] = {};
    (void)std::snprintf(contentMessage, sizeof(contentMessage),
                        "items=%llu;rendered=%llu;loading=%llu;batches=%llu",
                        static_cast<unsigned long long>(contentStats.items),
                        static_cast<unsigned long long>(contentStats.rendered),
                        static_cast<unsigned long long>(contentStats.loading),
                        static_cast<unsigned long long>(contentStats.batches));
    cb.record(cb.context, "Render.Content", Core::DiagnosticOutcome::Success, contentMessage,
              false);
    if (diagnosticObserver && frameIndex % 30 == 0)
        diagnosticObserver->Record("Render.Content", contentMessage);
}

void RuntimeFramePipeline::EmitResourceProbeIfChanged(
    bool resourceProbe, const Renderer::SceneRenderer& sceneRenderer,
    IGameDiagnosticSink& gameDiagnosticSink) {
    if (!resourceProbe)
        return;
    auto stats = sceneRenderer.ResidencyStats();
    if (stats.heldUnclaimed != lastHeldUnclaimed_ ||
        stats.fencedUnclaimed != lastFencedUnclaimed_) {
        lastHeldUnclaimed_ = stats.heldUnclaimed;
        lastFencedUnclaimed_ = stats.fencedUnclaimed;
        char text[128]{};
        std::snprintf(text, sizeof(text), "heldUnclaimed=%u;fencedUnclaimed=%u;tuples=%u",
                      stats.heldUnclaimed, stats.fencedUnclaimed, stats.tuples);
        gameDiagnosticSink.Record("Content.Retirement", text);
    }
}

void RuntimeFramePipeline::RecordGameDiagnostic(
    const char* stage, const char* message, bool critical, IGameDiagnosticSink* diagnosticObserver,
    bool componentProbe, bool meshModelProbe, std::uint64_t objectDomain,
    RuntimeSessionGeneration sessionGeneration, std::uint64_t surfaceGeneration,
    std::optional<FramePhase> currentPhase, World::WorldGeneration worldGeneration,
    Core::DiagnosticRecorder& diagnostics, const FramePipelineCallbacks& cb) noexcept {
    if (diagnosticObserver) {
        if (critical)
            diagnosticObserver->RecordCritical(stage, message);
        else
            diagnosticObserver->Record(stage, message);
    }
    if ((componentProbe || meshModelProbe) && stage && message && std::strlen(message) > 95 &&
        (!std::strcmp(stage, "Content.Operation") || !std::strcmp(stage, "Play.Census"))) {
        EmitChunkedProbeContext(stage, message, componentProbe, objectDomain, sessionGeneration,
                                surfaceGeneration, currentPhase, worldGeneration, diagnostics, cb);
        return;
    }
    const bool legacyLongContext =
        !critical && stage && message && std::strlen(message) > 95 &&
        (!std::strcmp(stage, "Content.Operation") || !std::strcmp(stage, "Play.Census"));
    const auto retentionClass =
        legacyLongContext
            ? Core::DiagnosticRetentionClass::Ordinary
            : (critical || (currentPhase && *currentPhase == FramePhase::WorldTransition)
                   ? Core::DiagnosticRetentionClass::Critical
                   : Core::DiagnosticRetentionClass::Automatic);
    diagnostics.Record(stage != nullptr ? stage : "Game.Diagnostic",
                       Core::DiagnosticOutcome::Success, sessionGeneration, surfaceGeneration,
                       message, currentPhase ? FramePhaseName(*currentPhase) : "", worldGeneration,
                       true, retentionClass);
}

void RuntimeFramePipeline::EmitChunkedProbeContext(
    const char* stage, const char* message, bool componentProbe, std::uint64_t objectDomain,
    RuntimeSessionGeneration sessionGeneration, std::uint64_t surfaceGeneration,
    std::optional<FramePhase> currentPhase, World::WorldGeneration worldGeneration,
    Core::DiagnosticRecorder& diagnostics, const FramePipelineCallbacks& cb) noexcept {
    char payload[576]{};
    const auto length =
        std::snprintf(payload, sizeof(payload), "stage=%s;message=%s", stage, message);
    bool valid =
        length > 0 && length < static_cast<int>(sizeof(payload)) && nextProbeContext_ != UINT64_MAX;
    if (valid)
        for (int i = 0; i < length; ++i)
            if (static_cast<unsigned char>(payload[i]) < 32 ||
                static_cast<unsigned char>(payload[i]) > 126) {
                valid = false;
                break;
            }
    if (!valid) {
        cb.record(cb.context, "Probe.ContextLoss", Core::DiagnosticOutcome::Failure,
                  "Unrepresentable or exhausted probe context", false);
        return;
    }
    const auto serial = nextProbeContext_++;
    const auto count = (static_cast<unsigned>(length) + 47) / 48;
    const auto partRetention = componentProbe ? Core::DiagnosticRetentionClass::Critical
                                              : Core::DiagnosticRetentionClass::Ordinary;
    for (unsigned part = 0; part < count; ++part) {
        char text[96]{};
        const auto offset = part * 48;
        const auto bytes = std::min(48u, static_cast<unsigned>(length) - offset);
        std::snprintf(text, sizeof(text), "g=%llx:%llx;p=%u/%u;%.*s",
                      static_cast<unsigned long long>(objectDomain),
                      static_cast<unsigned long long>(serial), part, count,
                      static_cast<int>(bytes), payload + offset);
        diagnostics.Record("Probe.ContextPart", Core::DiagnosticOutcome::Success, sessionGeneration,
                           surfaceGeneration, text,
                           currentPhase ? FramePhaseName(*currentPhase) : "", worldGeneration, true,
                           partRetention);
    }
}

} // namespace JetEngine::EngineRuntime
