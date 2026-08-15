#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "EntityTransform.h"
#include "ICommandList.h"
#include "InputSnapshot.h"
#include "RenderScene.h"

#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

// US1: the extraction seam. The pass and the viewpoint question run exactly
// once per frame, only in Extract; the snapshot is deterministic over an
// unchanged world; an unresolvable viewpoint draws nothing; and a mid-Tick
// drawable mark is visible in that same frame's snapshot. Contents are
// observed through the recorded scene-constant upload and draw commands --
// the same bytes the GPU would see.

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
            if (recorded == command) { ++count; }
        }
        return count;
    }
};

class RecordingCommandList final : public GraphicsRHI::ICommandList {
public:
    explicit RecordingCommandList(Recording& recording) noexcept : recording_(recording) {}
    void SetRenderTarget(GraphicsRHI::RenderTargetHandle) override {
        recording_.commands.push_back("SetTarget");
    }
    void ClearRenderTarget(GraphicsRHI::RenderTargetHandle, const GraphicsRHI::Color&,
                           GraphicsRHI::RenderTargetHandle) override {
        recording_.commands.push_back("Clear");
    }
    void BindGraphicsPipeline(GraphicsRHI::PipelineHandle) override {
        recording_.commands.push_back("Pipeline");
    }
    void BindVertexBuffer(GraphicsRHI::BufferHandle, std::uint32_t, std::uint64_t) override {
        recording_.commands.push_back("Vertex");
    }
    void BindConstantBuffer(GraphicsRHI::BufferHandle) override {
        recording_.commands.push_back("Constants");
    }
    void Draw(std::uint32_t vertexCount, std::uint32_t, std::uint32_t instanceCount) override {
        recording_.commands.push_back("Draw:" + std::to_string(vertexCount) + "x" +
                                      std::to_string(instanceCount));
    }

private:
    Recording& recording_;
};

class RecordingGraphics final : public GraphicsRHI::IGraphicsDevice {
public:
    RecordingGraphics() : commandList_(recording) {}
    Core::RuntimeResult Initialize() override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult WaitIdle() override { return Core::RuntimeResult::Success(); }
    void Shutdown() noexcept override {}
    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc& surface) override {
        surface.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
        surface.imageCount = 2;
        activeSurfaceGeneration_ = surface.generation;
        return Core::RuntimeResult::Success();
    }
    void UnloadRenderSurface(std::uint64_t) noexcept override { activeSurfaceGeneration_ = 0; }
    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&, const void*, std::size_t,
                                     GraphicsRHI::BufferHandle& outBuffer) override {
        outBuffer = GraphicsRHI::BufferHandle{nextBufferIndex_++, 1};
        return Core::RuntimeResult::Success();
    }
    void DestroyBuffer(GraphicsRHI::BufferHandle) noexcept override {}
    Core::RuntimeResult UpdateBuffer(GraphicsRHI::BufferHandle, const void* data,
                                     std::size_t byteSize) override {
        recording.lastConstants.assign(static_cast<const std::uint8_t*>(data),
                                       static_cast<const std::uint8_t*>(data) + byteSize);
        ++recording.updateCalls;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc&,
                                               GraphicsRHI::PipelineHandle& outPipeline) override {
        outPipeline = GraphicsRHI::PipelineHandle{1, 1};
        return Core::RuntimeResult::Success();
    }
    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle) noexcept override {}
    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t frameNumber,
                                                 GraphicsRHI::FrameContext& outFrame) override {
        outFrame = {activeSurfaceGeneration_, frameNumber, &commandList_,
                    GraphicsRHI::RenderTargetHandle{1, 1}};
        return {GraphicsRHI::FrameAcquireStatus::Ready, Core::RuntimeResult::Success()};
    }
    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext& frame) override {
        frame.Invalidate();
        return Core::RuntimeResult::Success();
    }
    void DiscardFrame(GraphicsRHI::FrameContext& frame) noexcept override { frame.Invalidate(); }

    Recording recording;

private:
    RecordingCommandList commandList_;
    std::uint64_t activeSurfaceGeneration_ = 0;
    std::uint32_t nextBufferIndex_ = 1;
};

// The scripted play session: a viewpoint entity at the origin, a configurable
// number of drawable entities, and one hidden entity a test can mark drawable
// from inside OnTick.
struct ExtractScript final {
    bool reportViewpoint = true;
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
    Math::Transform value = Math::Transform::identity();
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
    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc&) override {
        if (Script().failNextWorldOpen) {
            Script().failNextWorldOpen = false;
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Extraction.WorldOpening",
                                                "Scripted world-open failure.");
        }
        Script().viewpoint = world.CreateEntity();
        JET_CHECK(world.SetLocalTransform(Script().viewpoint, Math::Transform::identity()));
        for (std::size_t index = 0; index < Script().drawableCount; ++index) {
            const World::EntityId entity = world.CreateEntity();
            JET_CHECK(entity.IsValid());
            const float offset = static_cast<float>(index + 1);
            JET_CHECK(world.SetLocalTransform(entity, MakeTranslation(offset, -offset, 5.0f)));
            JET_CHECK(world.SetDrawable(entity, true));
        }
        Script().extra = world.CreateEntity();
        JET_CHECK(world.SetLocalTransform(Script().extra, MakeTranslation(9.0f, 9.0f, 9.0f)));
        return Core::RuntimeResult::Success();
    }
    void OnWorldClosing(World::World&) noexcept override {}
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& context) override {
        if (Script().markExtraOnTick && context.world != nullptr) {
            Script().markExtraOnTick = false;
            JET_CHECK(context.world->SetDrawable(Script().extra, true));
        }
        return Core::RuntimeResult::Success();
    }
    void OnShutdown() noexcept override {}
    [[nodiscard]] EngineRuntime::ViewpointDesc CurrentViewpoint() const override {
        EngineRuntime::ViewpointDesc viewpoint{};
        if (Script().reportViewpoint) { viewpoint.entity = Script().viewpoint; }
        return viewpoint;
    }
};

EngineRuntime::GameInstancePtr CreateExtractGameInstance() {
    return std::make_unique<ExtractGameInstance>();
}

GraphicsRHI::RenderSurfaceDesc Surface(std::uint64_t generation) {
    return {640, 480, GraphicsRHI::GraphicsFormat::Unknown, 0, generation};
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
            if (std::string(events[index].phaseName) != "Extract") { result.allInExtract = false; }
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
    EngineRuntime::EngineRuntime runtime(graphics, &CreateExtractGameInstance, 1);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    for (int frame = 0; frame < 3; ++frame) {
        const std::size_t mark = runtime.Diagnostics().Events().size();
        JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
        JET_CHECK(runtime.RenderFrame());

        const StageCount viewpoint = CountStage(runtime.Diagnostics(), mark, "Game.CurrentViewpoint");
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
    EngineRuntime::EngineRuntime runtime(graphics, &CreateExtractGameInstance, 2);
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
    EngineRuntime::EngineRuntime runtime(graphics, &CreateExtractGameInstance, 3);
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
            JET_CHECK(events[index].message == "droppedItems=1;itemCount=128");
            JET_CHECK(std::string(events[index].phaseName) == "Extract");
        }
    }
    JET_CHECK(dropEvents == 1);
    // The frame still draws the accepted 128 -- overflow never fails a frame.
    JET_CHECK(graphics.recording.CommandCount("Draw:3x128") == 1);

    JET_CHECK(runtime.FinalizeShutdown());
}

#endif // JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS

JET_TEST("1,000 frames over an unchanged world produce identical contents and order") {
    Script() = ExtractScript{};
    RecordingGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateExtractGameInstance, 4);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    graphics.recording.Reset();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    const std::vector<std::uint8_t> reference = graphics.recording.lastConstants;
    const std::vector<std::string> referenceCommands = graphics.recording.commands;
    JET_CHECK(!reference.empty());
    JET_CHECK(graphics.recording.CommandCount("Draw:3x2") == 1);

    for (int frame = 1; frame < 1000; ++frame) {
        graphics.recording.Reset();
        JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
        JET_CHECK(runtime.RenderFrame());
        // Byte-identical: same placements, same order, same composed view.
        JET_CHECK(graphics.recording.lastConstants == reference);
        JET_CHECK(graphics.recording.commands == referenceCommands);
    }

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("An invalid viewpoint entity yields a frame that draws nothing, not an undefined view") {
    Script() = ExtractScript{};
    Script().reportViewpoint = false;
    RecordingGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateExtractGameInstance, 5);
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
    JET_CHECK(graphics.recording.CommandCount("Draw:3x2") == 1);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("An entity marked drawable during OnTick appears in that same frame's snapshot") {
    Script() = ExtractScript{};
    RecordingGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateExtractGameInstance, 6);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    graphics.recording.Reset();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(graphics.recording.CommandCount("Draw:3x2") == 1);

    // The quickstart states this expectation and this is the test that pins
    // it: the mark lands mid-Tick, and that same frame's snapshot carries it.
    Script().markExtraOnTick = true;
    graphics.recording.Reset();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());
    JET_CHECK(graphics.recording.CommandCount("Draw:3x3") == 1);

    JET_CHECK(runtime.FinalizeShutdown());
}
