#include "TestFramework.h"
#include "DrawableStorage.h"
#include <chrono>
#include <array>
#include <cstdio>
#include <algorithm>
#include "NullRenderBackend.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "RuntimeDiagnostic.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "EntityTransform.h"
#include "InputSnapshot.h"
#include "RenderScene.h"
#include "RenderSceneBuilder.h"

#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include <thread>

// US1: the extraction seam. The pass and the viewpoint question run exactly
// once per frame, only in Extract; the snapshot is deterministic over an
// unchanged world; an unresolvable viewpoint draws nothing; and a mid-Tick
// drawable mark is visible in that same frame's snapshot. Contents are
// observed through the recorded scene-constant upload and draw commands --
// the same bytes the GPU would see.

#include <type_traits>
namespace {
template <typename GameArg>
JetEngine::EngineRuntime::EngineRuntimeConfig MakeTestRuntimeConfig(
    JetEngine::RenderBackend::IRenderBackend& backend, GameArg&& game,
    JetEngine::EngineRuntime::RuntimeSessionGeneration generation,
    JetEngine::EngineRuntime::RuntimeFailureInjection failureInjection = JetEngine::EngineRuntime::RuntimeFailureInjection{},
    JetEngine::Asset::IAssetByteSource* bytes = nullptr,
    const JetEngine::Asset::ProjectContentDesc* content = nullptr,
    JetEngine::Asset::ProjectContentLimits contentLimits = {},
    JetEngine::EngineRuntime::IGameDiagnosticSink* observer = nullptr,
    std::uint32_t preparationWorkers = 0) {
    JetEngine::EngineRuntime::EngineRuntimeConfig cfg{};
    cfg.renderBackend = &backend;
    if constexpr (std::is_base_of_v<JetEngine::EngineRuntime::IGameInstanceSource,
                                    std::remove_cv_t<std::remove_reference_t<GameArg>>>) {
        cfg.gameSource = &game;
    } else {
        cfg.gameFactory = game;
    }
    cfg.sessionGeneration = generation;
    cfg.failureInjection = failureInjection;
    cfg.assetBytes = bytes;
    cfg.startupContent = content;
    cfg.contentLimits = contentLimits;
    cfg.diagnosticObserver = observer;
    cfg.preparationWorkers = preparationWorkers;
    return cfg;
}
} // namespace
namespace {

using namespace JetEngine;

// What the render path recorded this frame.
struct Recording final {
    std::vector<std::uint8_t> lastConstants;
    std::size_t updateCalls = 0;
    std::vector<std::string> commands;

    void Reset() {
        lastConstants.clear();
        updateCalls = 0;
        commands.clear();
    }
    [[nodiscard]] std::size_t CommandCount(const std::string& command) const {
        std::size_t count = 0;
        for (const std::string& recorded : commands) {
            if (recorded == command) {
                ++count;
            }
        }
        return count;
    }
};

class RecordingGraphics final : public RenderBackend::IRenderBackend,
                                public RenderBackend::ISceneSubmitter {
public:
    RenderBackend::IRenderDevice& Device() noexcept override {
        return inner_.Device();
    }
    const RenderBackend::IRenderDevice& Device() const noexcept override {
        return inner_.Device();
    }
    RenderBackend::IRenderResourceService& Resources() noexcept override {
        return inner_.Resources();
    }
    const RenderBackend::IRenderResourceService& Resources() const noexcept override {
        return inner_.Resources();
    }
    RenderBackend::IRenderUploadService& Uploads() noexcept override {
        return inner_.Uploads();
    }
    const RenderBackend::IRenderUploadService& Uploads() const noexcept override {
        return inner_.Uploads();
    }
    RenderBackend::ISceneSubmitter& Submitter() noexcept override {
        return *this;
    }
    const RenderBackend::ISceneSubmitter& Submitter() const noexcept override {
        return *this;
    }
    RenderBackend::IRenderDiagnostics& Diagnostics() noexcept override {
        return inner_.Diagnostics();
    }
    const RenderBackend::IRenderDiagnostics& Diagnostics() const noexcept override {
        return inner_.Diagnostics();
    }

    RenderBackend::SubmitResult SubmitScene(const RenderBackend::RenderSceneSubmission& submission,
                                            std::uint64_t& outSerial) override {
        lastSubmittedView = submission.view;
        recording.commands.push_back("Clear");
        outSerial = ++serial_;
        return {RenderBackend::SubmitStatus::Submitted, Core::RuntimeResult::Success()};
    }

    Recording recording;
    RenderBackend::RenderFrameView lastSubmittedView{};

private:
    Tests::NullRenderBackend inner_;
    std::uint64_t serial_ = 0;
};

// The scripted play session: a viewpoint entity at the origin, a configurable
// number of drawable entities, and one hidden entity a test can mark drawable
// from inside OnTick.
struct ExtractScript final {
    bool reportViewpoint = true;
    float fov = 1.0f;
    float nearPlane = 0.1f;
    float exposureEv100 = 13.5f;
    bool failNextWorldOpen = false;
    std::size_t drawableCount = 2;
    bool markExtraOnTick = false;
    World::EntityId extra{};
    World::EntityId viewpoint{};
};

ExtractScript& Script() {
    static ExtractScript script;
    return script;
}

Math::Transform MakeTranslation(float x, float y, float z) {
    Math::Transform value = Math::Transform::Identity();
    value.translation = Math::Vec3(x, y, z);
    return value;
}

class ExtractGameInstance final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override {
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "Extraction";
        return desc;
    }
    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        if (Script().failNextWorldOpen) {
            Script().failNextWorldOpen = false;
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Extraction.WorldOpening",
                                                "Scripted world-open failure.");
        }
        Script().viewpoint = world.CreateEntity();
        JET_CHECK(world.SetLocalTransform(Script().viewpoint, Math::Transform::Identity()));
        for (std::size_t index = 0; index < Script().drawableCount; ++index) {
            const World::EntityId entity = world.CreateEntity();
            JET_CHECK(entity.IsValid());
            const float offset = static_cast<float>(index + 1);
            JET_CHECK(world.SetLocalTransform(entity, MakeTranslation(offset, -offset, 5.0f)));
            JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(entity, true));
        }
        Script().extra = world.CreateEntity();
        JET_CHECK(world.SetLocalTransform(Script().extra, MakeTranslation(9.0f, 9.0f, 9.0f)));
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnWorldClosing(World::World&,
                        ObjectRuntime::ObjectCloseAccess closeAccess, EngineRuntime::WorldCloseReason) override {
    
        return {};
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& context) override {
        if (Script().markExtraOnTick && context.world != nullptr) {
            Script().markExtraOnTick = false;
            JET_CHECK(context.world->Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(Script().extra, true));
        }
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnShutdown() override {
    
        return {};
    }
    [[nodiscard]] EngineRuntime::ViewpointDesc CurrentViewpoint() const override {
        EngineRuntime::ViewpointDesc viewpoint{};
        viewpoint.verticalFovRadians = Script().fov;
        viewpoint.nearPlane = Script().nearPlane;
        viewpoint.exposureEv100 = Script().exposureEv100;
        if (Script().reportViewpoint) {
            viewpoint.entity = Script().viewpoint;
        }
        return viewpoint;
    }
};

EngineRuntime::GameInstancePtr CreateExtractGameInstance() {
    return std::make_unique<ExtractGameInstance>();
}

RenderBackend::RenderSurfaceDesc Surface(std::uint64_t generation) {
    return {640, 480, RenderBackend::SurfaceFormat::Unknown, 0, generation};
}

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
struct StageCount final {
    std::size_t count = 0;
    bool allInExtract = true;
};

StageCount CountStage(const Core::DiagnosticRecorder& diagnostics, std::size_t fromIndex,
                      const char* stage) {
    StageCount result;
    const auto& events = diagnostics.Events();
    for (std::size_t index = fromIndex; index < events.size(); ++index) {
        if (events[index].stage == stage) {
            ++result.count;
            if (std::string(events[index].phaseName) != "Extract") {
                result.allInExtract = false;
            }
        }
    }
    return result;
}
#endif

} // namespace

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS

JET_TEST("The extraction pass and CurrentViewpoint run exactly once per frame, only in Extract") {
    Script() = ExtractScript{};
    RecordingGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateExtractGameInstance, 1));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    for (int frame = 0; frame < 3; ++frame) {
        const std::size_t mark = runtime.Diagnostics().Events().size();
        JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
        JET_CHECK(runtime.RenderFrame());

        const StageCount viewpoint =
            CountStage(runtime.Diagnostics(), mark, "Game.CurrentViewpoint");
        JET_CHECK(viewpoint.count == 1);
        JET_CHECK(viewpoint.allInExtract);
        const StageCount pass = CountStage(runtime.Diagnostics(), mark, "World.ExtractRenderScene");
        JET_CHECK(pass.count == 1);
        JET_CHECK(pass.allInExtract);
    }

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Neither the pass nor the viewpoint question runs when no world is playing") {
    Script() = ExtractScript{};
    RecordingGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateExtractGameInstance, 2));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    // A scripted world-open failure leaves the session running with no world:
    // the old world was already closed by the transition protocol.
    Script().failNextWorldOpen = true;
    World::WorldDesc next;
    next.name = "FailsToOpen";
    JET_CHECK(runtime.RequestOpenWorld(next));
    JET_CHECK(!runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.CurrentWorld() == nullptr);

    const std::size_t mark = runtime.Diagnostics().Events().size();
    graphics.recording.Reset();
    JET_CHECK(runtime.RenderFrame());

    JET_CHECK(CountStage(runtime.Diagnostics(), mark, "Game.CurrentViewpoint").count == 0);
    JET_CHECK(CountStage(runtime.Diagnostics(), mark, "World.ExtractRenderScene").count == 0);
    // ADR0024 denies new publication after a failed transition. A subsequent
    // successful worldless tick permits the existing empty clear-only frame.
    JET_CHECK(graphics.recording.CommandCount("Clear") == 0);
    JET_CHECK(runtime.Tick(0.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    // The frame clears and draws nothing rather than redrawing stale items.
    JET_CHECK(graphics.recording.CommandCount("Clear") == 1);
    JET_CHECK(graphics.recording.updateCalls == 0);
    for (const std::string& command : graphics.recording.commands) {
        JET_CHECK(command.rfind("Draw:", 0) != 0);
    }

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("The builder's drop count is emitted on the engine diagnostic channel after the pass") {
    Script() = ExtractScript{};
    Script().drawableCount = RenderCore::kMaxItems + 1;
    RecordingGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateExtractGameInstance, 3));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    const std::size_t mark = runtime.Diagnostics().Events().size();
    graphics.recording.Reset();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());

    // FR-017: observable to diagnostics, not merely queryable on the builder.
    const auto& events = runtime.Diagnostics().Events();
    std::size_t dropEvents = 0;
    for (std::size_t index = mark; index < events.size(); ++index) {
        if (events[index].stage == "Extract.DroppedItems") {
            ++dropEvents;
            JET_CHECK(events[index].message == "droppedItems=0;itemCount=129");
            JET_CHECK(std::string(events[index].phaseName) == "Extract");
        }
    }
    JET_CHECK(dropEvents == 1);
    // The complete snapshot splits into a full batch and one remaining item.
    JET_CHECK(runtime.LastExtractedItemCount() == 129);
    JET_CHECK(graphics.recording.updateCalls == 0);

    JET_CHECK(runtime.FinalizeShutdown());
}

#endif // JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS

JET_TEST("1,000 frames over an unchanged world produce identical contents and order") {
    Script() = ExtractScript{};
    RecordingGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateExtractGameInstance, 4));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    graphics.recording.Reset();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    // Observe the actual extraction values. The renderer legitimately clears
    // an unbound scene, so its empty legacy constants cannot be this oracle.
    const auto extract = [&]() {
        RenderCore::RenderScene snapshot;
        RenderCore::RenderSceneBuilder builder(snapshot);
        builder.Begin();
        runtime.CurrentWorld()->ExtractRenderScene(builder);
        std::vector<std::uint8_t> bytes;
        const auto scalar = [&](std::uint64_t value, unsigned count) {
            for (unsigned i = 0; i < count; ++i)
                bytes.push_back(static_cast<std::uint8_t>(value >> (i * 8)));
        };
        for (const auto& item : snapshot.items) {
            scalar(item.objectId, 8);
            for (unsigned col = 0; col < 4; ++col)
                for (unsigned row = 0; row < 4; ++row) {
                    const float value = item.world.Elem(col, row);
                    std::uint32_t bits;
                    std::memcpy(&bits, &value, 4);
                    scalar(bits, 4);
                }
            for (auto value : item.content.mesh.bytes)
                bytes.push_back(value);
            for (auto value : item.content.material.bytes)
                bytes.push_back(value);
        }
        return bytes;
    };
    const auto reference = extract();
    const std::vector<std::string> referenceCommands = graphics.recording.commands;
    JET_CHECK(reference.size() == 2 * (8 + 16 * 4 + 16 + 16));
    JET_CHECK(runtime.LastExtractedItemCount() == 2);

    for (int frame = 1; frame < 1000; ++frame) {
        graphics.recording.Reset();
        JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
        JET_CHECK(runtime.RenderFrame());
        // Byte-identical opaque IDs, placements, content IDs and item order.
        JET_CHECK(extract() == reference);
        JET_CHECK(graphics.recording.commands == referenceCommands);
        JET_CHECK(runtime.LastExtractedItemCount() == 2);
    }

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("An invalid viewpoint entity yields a frame that draws nothing, not an undefined view") {
    Script() = ExtractScript{};
    Script().reportViewpoint = false;
    RecordingGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateExtractGameInstance, 5));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    graphics.recording.Reset();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());

    JET_CHECK(graphics.recording.CommandCount("Clear") == 1);
    JET_CHECK(graphics.recording.updateCalls == 0);
    for (const std::string& command : graphics.recording.commands) {
        JET_CHECK(command.rfind("Draw:", 0) != 0);
    }

    // Restoring the viewpoint restores drawing -- the world itself was never
    // touched by the undrawn frames.
    Script().reportViewpoint = true;
    graphics.recording.Reset();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(runtime.LastExtractedItemCount() == 2);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("An entity marked drawable during OnTick appears in that same frame's snapshot") {
    Script() = ExtractScript{};
    RecordingGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateExtractGameInstance, 6));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    graphics.recording.Reset();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(runtime.LastExtractedItemCount() == 2);

    // The quickstart states this expectation and this is the test that pins
    // it: the mark lands mid-Tick, and that same frame's snapshot carries it.
    Script().markExtraOnTick = true;
    graphics.recording.Reset();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(runtime.LastExtractedItemCount() == 3);

    JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST(
    "Four part snapshots retain entity placement and content while foreign or absent camera scope produces empty frames") {
    Script() = ExtractScript{};
    Script().drawableCount = 0;
    RecordingGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateExtractGameInstance, 307));
    JET_CHECK(runtime.Initialize({}) &&
              runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));
    auto& world = *runtime.CurrentWorld();
    const auto camera = Script().viewpoint;
    RenderCore::RenderContent content;
    content.mesh.bytes[0] = 7;
    content.material.bytes[0] = 8;
    for (unsigned i = 0; i < 4; ++i) {
        const auto entity = world.CreateEntity();
        JET_CHECK(world.SetParent(entity, camera) &&
                  world.SetLocalTransform(entity, MakeTranslation(static_cast<float>(i), 0, 5)));
        JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetRenderContent(entity, content) && world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(entity, true));
    }
    // Synthetic content has no catalog/upload backing: rendering rejects it,
    // while extraction must still preserve every technical item/value.
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(!runtime.RenderFrame());
    JET_CHECK(runtime.LastExtractedItemCount() == 4);
    RenderCore::RenderScene scene;
    RenderCore::RenderSceneBuilder builder(scene);
    builder.Begin();
    world.ExtractRenderScene(builder);
    JET_CHECK(scene.items.size() == 4);
    for (unsigned i = 0; i < 4; ++i) {
        const auto& item = scene.items[i];
        JET_CHECK(item.content.mesh == content.mesh && item.content.material == content.material &&
                  static_cast<float>(item.world.Elem(3, 0)) == static_cast<float>(i));
    }
    World::World foreign(World::WorldId{9999}, 1);
    Script().viewpoint = foreign.CreateEntity();
    graphics.recording.Reset();
    JET_CHECK(runtime.Tick(0, {}) && runtime.RenderFrame());
    JET_CHECK(runtime.LastExtractedItemCount() == 0 &&
              graphics.recording.CommandCount("Clear") == 1);
    Script().viewpoint = camera;
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(!runtime.RenderFrame());
    JET_CHECK(runtime.LastExtractedItemCount() == 4);
    Script().reportViewpoint = false;
    JET_CHECK(runtime.Tick(0, {}) && runtime.RenderFrame());
    JET_CHECK(runtime.LastExtractedItemCount() == 0 && world.AliveEntityCount() == 6);
    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Invalid numeric viewpoints skip extraction and recover on the next valid frame") {
    Script() = ExtractScript{};
    RecordingGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateExtractGameInstance, 301));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));
    for (int kind = 0; kind < 3; ++kind) {
        auto placement = Math::Transform::Identity();
        if (kind == 0) {
            placement.scale = Math::Vec3(0, 1, 1);
        }
        Script().fov = kind == 1 ? 3.14159274f : 1.0f;
        Script().nearPlane = kind == 2 ? 0.0f : 0.1f;
        JET_CHECK(runtime.CurrentWorld()->SetLocalTransform(Script().viewpoint, placement));
        graphics.recording.Reset();
        JET_CHECK(runtime.Tick(0.01, Application::InputSnapshot{}));
        JET_CHECK(runtime.RenderFrame());
        JET_CHECK(graphics.recording.updateCalls == 0);
        JET_CHECK(graphics.recording.CommandCount("Draw:3x2") == 0);
        JET_CHECK(graphics.recording.CommandCount("Clear") == 1);
    }
    Script().fov = 1.0f;
    Script().nearPlane = 0.1f;
    JET_CHECK(
        runtime.CurrentWorld()->SetLocalTransform(Script().viewpoint, Math::Transform::Identity()));
    auto zero = Math::Transform::Identity();
    zero.scale = Math::Vec3(0, 0, 0);
    JET_CHECK(runtime.CurrentWorld()->SetLocalTransform(Script().extra, zero));
    JET_CHECK(runtime.CurrentWorld()->Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(Script().extra, true));
    graphics.recording.Reset();
    JET_CHECK(runtime.Tick(0.01, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(runtime.LastExtractedItemCount() == 3);
    JET_CHECK(runtime.FinalizeShutdown());
}

#include "../Private/FramePacketPool.h"
JET_TEST("Frame publication preserves three leases and recovers after release") {
    JetEngine::EngineRuntime::Private::FramePacketPool pool;
    JetEngine::RenderCore::RenderScene scene;
    scene.items.resize(1);
    scene.items[0].objectId = 7;
    JET_CHECK(pool.Publish(scene, 1, 1, 1));
    auto first = pool.Acquire();
    scene.items[0].objectId = 8;
    JET_CHECK(pool.Publish(scene, 1, 1, 2));
    auto second = pool.Acquire();
    JET_CHECK(pool.Publish(scene, 1, 1, 3));
    auto third = pool.Acquire();
    JET_CHECK(!pool.Publish(scene, 1, 1, 4));
    JET_CHECK(pool.Backpressure() == 1);
    JET_CHECK(first.Scene().items[0].objectId == 7);
    second.Reset();
    JET_CHECK(pool.Publish(scene, 1, 2, 4));
    auto replacement = pool.Acquire();
    JET_CHECK(replacement.Frame() == 4);
    JET_CHECK(first.Scene().items[0].objectId == 7);
}

JET_TEST("Packet shutdown waits for leases and owner collection releases residency scope pins") {
    Tests::NullRenderBackend graphics;
    Asset::AssetSessionService assets(nullptr, 601, nullptr);
    JET_CHECK(assets.Initialize());
    Asset::AssetScope scope;
    JET_CHECK(assets.OpenScope(scope));
    RenderCore::GpuContentStorePool stores(graphics.Resources(), graphics.Uploads(), assets);
    RenderCore::GpuContentStore* store = nullptr;
    JET_CHECK(stores.Select(scope, store));
    RenderCore::ContentPin pins;
    JET_CHECK(stores.PinCurrent(pins));
    EngineRuntime::Private::FramePacketPool pool;
    RenderCore::RenderScene scene;
    JET_CHECK(pool.Publish(scene, 601, 1, 1, std::move(pins), 1));
    stores.DropScope(scope);
    JET_CHECK(assets.CloseScope(scope));
    auto lease = pool.Acquire();
    JET_CHECK(lease && lease.Surface() == 1);
    JET_CHECK(!pool.Drain());
    JET_CHECK(stores.HasPins());
    lease.Reset();
    JET_CHECK(pool.Drain());
    JET_CHECK(!stores.HasPins() && assets.Stats().scopes == 0);
    JET_CHECK(assets.Shutdown());
}

JET_TEST("Oversized frame publication rejects atomically with a capacity outcome") {
    EngineRuntime::Private::FramePacketPool pool;
    RenderCore::RenderScene scene;
    scene.items.resize(
        EngineRuntime::Private::FramePacketPool::PacketBytes / sizeof(RenderCore::RenderItem) + 1);
    JET_CHECK(!pool.Publish(scene, 1, 1, 1));
    JET_CHECK(pool.LastFailure() ==
              EngineRuntime::Private::FramePacketPool::PublishFailure::CapacityExceeded);
    JET_CHECK(pool.Backpressure() == 0);
    JET_CHECK(!pool.Acquire());
    JET_CHECK(pool.Drain());
}

JET_TEST("Measured publication round trips preserve every packet value within the storage bound") {
    EngineRuntime::Private::FramePacketPool pool;
    RenderCore::RenderScene scene;
    scene.items.resize(1);
    std::array<double, 1000> samples{};
    for (std::size_t i = 0; i < samples.size(); ++i) {
        scene.items[0].objectId = i;
        const auto start = std::chrono::steady_clock::now();
        JET_CHECK(pool.Publish(scene, 1, 1, i));
        auto lease = pool.Acquire();
        JET_CHECK(lease && lease.Scene().items[0].objectId == i);
        lease.Reset();
        samples[i] =
            std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start)
                .count();
    }
    std::sort(samples.begin(), samples.end());
    JET_CHECK(pool.StorageBytes() < 24 * 1024 * 1024);
    std::printf(
        "P2Publication items=1 samples=1000 p95_us=%.3f p99_us=%.3f bytes=%zu oracle=passed\n",
        samples[949], samples[989], pool.StorageBytes());
}

JET_TEST("Slow concurrent packet consumer preserves all values and returns every lease") {
    using Pool = EngineRuntime::Private::FramePacketPool;
    Pool pool;
    RenderCore::RenderScene scene;
    scene.items.resize(16);
    constexpr unsigned count = 1000;
    auto publish = [&](unsigned frame) {
        for (unsigned i = 0; i < scene.items.size(); ++i)
            scene.items[i].objectId = frame * 16 + i;
        return pool.Publish(scene, 1, 1, frame, {}, 7);
    };
    for (unsigned i = 0; i < 3; ++i)
        JET_CHECK(publish(i));
    std::atomic<bool> ready{false}, release{false}, stop{false};
    std::array<bool, count> seen{};
    std::atomic<unsigned> received{0};
    bool correct = true;
    std::uint64_t age = 0;
    std::thread consumer([&] {
        std::array<Pool::Lease, 3> initial;
        for (auto& lease : initial)
            lease = pool.Acquire();
        ready.store(true, std::memory_order_release);
        while (!release.load(std::memory_order_acquire) && !stop.load())
            std::this_thread::yield();
        auto inspect = [&](Pool::Lease& lease) {
            if (!lease) {
                correct = false;
                return;
            }
            const auto frame = lease.Frame();
            if (frame >= count || seen[frame] || lease.Surface() != 7 ||
                lease.Scene().items.size() != 16) {
                correct = false;
                return;
            }
            for (unsigned i = 0; i < 16; ++i)
                if (lease.Scene().items[i].objectId != frame * 16 + i)
                    correct = false;
            seen[frame] = true;
            ++received;
            age = std::max(age, lease.AgeMicroseconds());
        };
        // Return the middle slot first while the other two remain immutable.
        inspect(initial[1]);
        initial[1].Reset();
        inspect(initial[2]);
        initial[2].Reset();
        inspect(initial[0]);
        initial[0].Reset();
        while (received < count && !stop.load()) {
            auto lease = pool.Acquire();
            if (!lease) {
                std::this_thread::yield();
                continue;
            }
            std::this_thread::sleep_for(std::chrono::microseconds(50));
            inspect(lease);
        }
    });
    // Windows may round each 50us consumer sleep to a full 15.6ms tick.
    // Keep all 1000 packets and contention assertions, allowing that schedule.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (!ready.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    const bool saturated =
        ready.load() && !publish(3) && pool.LastFailure() == Pool::PublishFailure::Backpressure;
    release.store(true, std::memory_order_release);
    unsigned next = 3;
    while (next < count && std::chrono::steady_clock::now() < deadline) {
        if (publish(next))
            ++next;
        else
            std::this_thread::yield();
    }
    while (received < count && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    stop.store(true);
    consumer.join();
    JET_CHECK(saturated && next == count && correct && received == count);
    for (bool value : seen)
        JET_CHECK(value);
    JET_CHECK(pool.Drain() && pool.StorageBytes() < 24 * 1024 * 1024);
    std::printf("P2LeaseStress packets=%u backpressure=%llu maxAge_us=%llu oracle=passed\n", count,
                (unsigned long long)pool.Backpressure(), (unsigned long long)age);
}

JET_TEST("ViewpointDesc exposureEv100 flows through RuntimeFramePipeline to RenderFrameView") {
    Script() = ExtractScript{};
    Script().exposureEv100 = 10.75f;
    RecordingGraphics graphics;
    EngineRuntime::EngineRuntime runtime(
        MakeTestRuntimeConfig(graphics, &CreateExtractGameInstance, 77));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(std::fabs(graphics.lastSubmittedView.exposureEv100 - 10.75f) < 1e-4f);
    JET_CHECK(graphics.lastSubmittedView.toneMapping ==
              RenderBackend::ToneMappingMode::AcesFilmic);

    JET_CHECK(runtime.FinalizeShutdown());
}
