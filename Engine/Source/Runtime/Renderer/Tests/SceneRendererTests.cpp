#include "TestFramework.h"

#include "FrameContext.h"
#include "ICommandList.h"
#include "IGraphicsDevice.h"
#include "RenderSceneBuilder.h"
#include "SceneRenderer.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

// US1: the renderer track. A snapshot of N items becomes exactly one
// constant-buffer update, one constant bind, one pipeline bind, one
// vertex-buffer bind, and one draw with N instances -- and the composed
// view-projection matrix matches a CPU-computed expectation, because nothing
// else pins the shader-side multiplication order.

namespace {

using namespace JetEngine;

constexpr float kEpsilon = 1e-5f;

enum class RecordedCommand {
    SetRenderTarget,
    ClearRenderTarget,
    BindGraphicsPipeline,
    BindVertexBuffer,
    BindConstantBuffer,
    Draw,
};

struct CommandRecord final {
    RecordedCommand command;
    GraphicsRHI::RenderTargetHandle renderTarget{};
    GraphicsRHI::PipelineHandle pipeline{};
    GraphicsRHI::BufferHandle buffer{};
    std::uint32_t stride{0};
    std::uint32_t vertexCount{0};
    std::uint32_t firstVertex{0};
    std::uint32_t instanceCount{0};
    // The depth handle the clear carried. Invalid unless the frame lent one.
    GraphicsRHI::RenderTargetHandle depthTarget{};
};

class RecordingCommandList final : public GraphicsRHI::ICommandList {
public:
    void SetRenderTarget(GraphicsRHI::RenderTargetHandle renderTarget) override {
        records.push_back({RecordedCommand::SetRenderTarget, renderTarget});
    }
    void ClearRenderTarget(GraphicsRHI::RenderTargetHandle renderTarget,
                           const GraphicsRHI::Color&,
                           GraphicsRHI::RenderTargetHandle depthTarget) override {
        CommandRecord record{RecordedCommand::ClearRenderTarget, renderTarget};
        record.depthTarget = depthTarget;
        records.push_back(record);
    }
    void BindGraphicsPipeline(GraphicsRHI::PipelineHandle pipeline) override {
        CommandRecord record{RecordedCommand::BindGraphicsPipeline};
        record.pipeline = pipeline;
        records.push_back(record);
    }
    void BindVertexBuffer(GraphicsRHI::BufferHandle buffer, std::uint32_t stride,
                          std::uint64_t) override {
        CommandRecord record{RecordedCommand::BindVertexBuffer};
        record.buffer = buffer;
        record.stride = stride;
        records.push_back(record);
    }
    void BindConstantBuffer(GraphicsRHI::BufferHandle buffer) override {
        CommandRecord record{RecordedCommand::BindConstantBuffer};
        record.buffer = buffer;
        records.push_back(record);
    }
    void Draw(std::uint32_t vertexCount, std::uint32_t firstVertex,
              std::uint32_t instanceCount) override {
        CommandRecord record{RecordedCommand::Draw};
        record.vertexCount = vertexCount;
        record.firstVertex = firstVertex;
        record.instanceCount = instanceCount;
        records.push_back(record);
    }

    [[nodiscard]] std::size_t Count(RecordedCommand command) const {
        std::size_t count = 0;
        for (const CommandRecord& record : records) {
            if (record.command == command) { ++count; }
        }
        return count;
    }

    std::vector<CommandRecord> records;
};

class RecordingGraphicsDevice final : public GraphicsRHI::IGraphicsDevice {
public:
    Core::RuntimeResult Initialize() override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult WaitIdle() override { return Core::RuntimeResult::Success(); }
    void Shutdown() noexcept override {}
    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc&) override {
        return Core::RuntimeResult::Success();
    }
    void UnloadRenderSurface(std::uint64_t) noexcept override {}
    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc& desc, const void* initialData,
                                     std::size_t initialDataSize,
                                     GraphicsRHI::BufferHandle& outBuffer) override {
        if (desc.usage == GraphicsRHI::BufferUsage::Uniform) {
            uniformDesc = desc;
            outBuffer = uniformHandle;
        } else {
            vertexDesc = desc;
            receivedVertexData = initialData != nullptr && initialDataSize == desc.byteSize;
            outBuffer = vertexHandle;
        }
        return Core::RuntimeResult::Success();
    }
    void DestroyBuffer(GraphicsRHI::BufferHandle buffer) noexcept override {
        destroyedBuffers.push_back(buffer);
    }
    Core::RuntimeResult UpdateBuffer(GraphicsRHI::BufferHandle buffer, const void* data,
                                     std::size_t byteSize) override {
        updatedBuffer = buffer;
        lastUpdate.assign(static_cast<const std::uint8_t*>(data),
                          static_cast<const std::uint8_t*>(data) + byteSize);
        ++updateCalls;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc& desc,
                                               GraphicsRHI::PipelineHandle& outPipeline) override {
        pipelineDesc = desc;
        outPipeline = pipelineHandle;
        return Core::RuntimeResult::Success();
    }
    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle) noexcept override {}
    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t,
                                                 GraphicsRHI::FrameContext&) override {
        return {GraphicsRHI::FrameAcquireStatus::Skipped, Core::RuntimeResult::Success()};
    }
    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext& frame) override {
        frame.Invalidate();
        return Core::RuntimeResult::Success();
    }
    void DiscardFrame(GraphicsRHI::FrameContext& frame) noexcept override { frame.Invalidate(); }

    const GraphicsRHI::BufferHandle vertexHandle{7, 1};
    const GraphicsRHI::BufferHandle uniformHandle{9, 1};
    const GraphicsRHI::PipelineHandle pipelineHandle{11, 1};
    GraphicsRHI::BufferDesc vertexDesc{};
    GraphicsRHI::BufferDesc uniformDesc{};
    GraphicsRHI::GraphicsPipelineDesc pipelineDesc{};
    GraphicsRHI::BufferHandle updatedBuffer{};
    std::vector<std::uint8_t> lastUpdate;
    std::vector<GraphicsRHI::BufferHandle> destroyedBuffers;
    std::size_t updateCalls = 0;
    bool receivedVertexData = false;
};

// Reads one column-major matrix out of the uploaded constant blob.
// The blob layout mirrors the shader block: viewProjection first, then one
// world matrix per item slot, 64 bytes each.
float BlobElem(const std::vector<std::uint8_t>& blob, std::size_t matrixIndex, int column,
               int row) {
    float value = 0.0f;
    const std::size_t offset =
        matrixIndex * 16 * sizeof(float) + (static_cast<std::size_t>(column) * 4 + row) * sizeof(float);
    std::memcpy(&value, blob.data() + offset, sizeof(float));
    return value;
}

void CheckScalar(float actual, float expected) {
    JET_CHECK(std::fabs(actual - expected) <= kEpsilon);
}

GraphicsRHI::RenderSurfaceDesc UsableSurface() {
    return {1280, 720, GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm, 2, 1};
}

Math::Mat4 MakeTranslation(float x, float y, float z) {
    return Math::Mat4::translation(Math::Vec3(x, y, z));
}

// Two records are the same recorded command when every field the backend would
// act on matches -- the command itself, the handles it names, and the counts it
// carries.
bool SameCommand(const CommandRecord& left, const CommandRecord& right) {
    return left.command == right.command && left.renderTarget == right.renderTarget &&
           left.depthTarget == right.depthTarget && left.pipeline == right.pipeline &&
           left.buffer == right.buffer && left.stride == right.stride &&
           left.vertexCount == right.vertexCount && left.firstVertex == right.firstVertex &&
           left.instanceCount == right.instanceCount;
}

bool SameStream(const std::vector<CommandRecord>& left, const std::vector<CommandRecord>& right) {
    if (left.size() != right.size()) { return false; }
    for (std::size_t index = 0; index < left.size(); ++index) {
        if (!SameCommand(left[index], right[index])) { return false; }
    }
    return true;
}

} // namespace

JET_TEST("Two items produce one update, one constant bind, one pipeline bind, one vertex bind, "
         "and one draw with instance count 2") {
    RecordingGraphicsDevice graphics;
    Renderer::SceneRenderer renderer;
    JET_CHECK(renderer.Initialize(graphics, UsableSurface()));
    JET_CHECK(graphics.vertexDesc.IsValid());
    JET_CHECK(graphics.receivedVertexData);
    // The scene constants travel in a CPU-writable uniform buffer sized to
    // the full block: one view-projection plus kMaxItems world matrices.
    JET_CHECK(graphics.uniformDesc.usage == GraphicsRHI::BufferUsage::Uniform);
    JET_CHECK(graphics.uniformDesc.memoryUsage == GraphicsRHI::MemoryUsage::CpuToGpu);
    JET_CHECK(graphics.uniformDesc.byteSize ==
              (RenderCore::kMaxItems + 1) * 16 * sizeof(float));

    RenderCore::RenderScene scene;
    RenderCore::RenderSceneBuilder builder(scene);
    builder.Begin();
    RenderCore::RenderView view{};
    view.view = MakeTranslation(1.0f, 2.0f, 3.0f);
    view.projection = Math::Mat4::scale(Math::Vec3(2.0f, 3.0f, 4.0f));
    builder.SetView(view);
    JET_CHECK(builder.AddItem(1, MakeTranslation(10.0f, 0.0f, 0.0f)));
    JET_CHECK(builder.AddItem(2, MakeTranslation(0.0f, -20.0f, 0.0f)));

    RecordingCommandList commandList;
    const GraphicsRHI::RenderTargetHandle renderTarget{3, 1};
    GraphicsRHI::FrameContext frame{1, 1, &commandList, renderTarget};
    JET_CHECK(renderer.Render(scene, frame));

    // One of each -- zero per-item updates or binds (research R2).
    JET_CHECK(graphics.updateCalls == 1);
    JET_CHECK(graphics.updatedBuffer == graphics.uniformHandle);
    JET_CHECK(commandList.Count(RecordedCommand::ClearRenderTarget) == 1);
    JET_CHECK(commandList.Count(RecordedCommand::BindGraphicsPipeline) == 1);
    JET_CHECK(commandList.Count(RecordedCommand::BindConstantBuffer) == 1);
    JET_CHECK(commandList.Count(RecordedCommand::BindVertexBuffer) == 1);
    JET_CHECK(commandList.Count(RecordedCommand::Draw) == 1);
    const CommandRecord& draw = commandList.records.back();
    JET_CHECK(draw.command == RecordedCommand::Draw);
    JET_CHECK(draw.vertexCount == 3);
    JET_CHECK(draw.firstVertex == 0);
    JET_CHECK(draw.instanceCount == 2);

    // The composed matrix, asserted against a CPU-computed expectation.
    // view = translation T(1,2,3); projection = diagonal scale S(2,3,4).
    // projection * view must therefore scale the axes and carry translation
    // (2, 6, 12) -- the other order would carry (1, 2, 3). This is the pin on
    // the multiplication order the shader depends on.
    JET_CHECK(graphics.lastUpdate.size() == graphics.uniformDesc.byteSize);
    CheckScalar(BlobElem(graphics.lastUpdate, 0, 0, 0), 2.0f);
    CheckScalar(BlobElem(graphics.lastUpdate, 0, 1, 1), 3.0f);
    CheckScalar(BlobElem(graphics.lastUpdate, 0, 2, 2), 4.0f);
    CheckScalar(BlobElem(graphics.lastUpdate, 0, 3, 3), 1.0f);
    CheckScalar(BlobElem(graphics.lastUpdate, 0, 3, 0), 2.0f);
    CheckScalar(BlobElem(graphics.lastUpdate, 0, 3, 1), 6.0f);
    CheckScalar(BlobElem(graphics.lastUpdate, 0, 3, 2), 12.0f);
    CheckScalar(BlobElem(graphics.lastUpdate, 0, 0, 1), 0.0f);

    // Each item's world matrix landed in its own row, in snapshot order.
    CheckScalar(BlobElem(graphics.lastUpdate, 1, 3, 0), 10.0f);
    CheckScalar(BlobElem(graphics.lastUpdate, 1, 3, 1), 0.0f);
    CheckScalar(BlobElem(graphics.lastUpdate, 2, 3, 0), 0.0f);
    CheckScalar(BlobElem(graphics.lastUpdate, 2, 3, 1), -20.0f);

    renderer.UnloadSurface(1);
    renderer.Shutdown();
}

JET_TEST("An empty snapshot clears the target and records no draw, update, or bind") {
    RecordingGraphicsDevice graphics;
    Renderer::SceneRenderer renderer;
    JET_CHECK(renderer.Initialize(graphics, UsableSurface()));

    RenderCore::RenderScene scene;
    RenderCore::RenderSceneBuilder builder(scene);
    builder.Begin();

    RecordingCommandList commandList;
    GraphicsRHI::FrameContext frame{1, 1, &commandList, GraphicsRHI::RenderTargetHandle{3, 1}};
    JET_CHECK(renderer.Render(scene, frame));

    JET_CHECK(commandList.Count(RecordedCommand::ClearRenderTarget) == 1);
    JET_CHECK(commandList.Count(RecordedCommand::Draw) == 0);
    JET_CHECK(commandList.Count(RecordedCommand::BindConstantBuffer) == 0);
    JET_CHECK(graphics.updateCalls == 0);

    renderer.Shutdown();
}

// The pair half of the convention pin, headless (research R5). Two items at
// different view depths, described in both orders: what is recorded must not
// depend on the order they were described in, because distance decides the
// overlap on the device and nothing in this layer sorts. The clear must carry
// the frame's depth target, or nothing resets the buffer between frames and
// the second frame resolves against the first one's depths.
JET_TEST("The same two items at different depths record the same stream in either order") {
    // Overlapping in X and Y, four units apart in depth: the near item is the
    // one at z = 3. Which of the two is described first is the only difference
    // between the runs below.
    const Math::Mat4 nearItem = MakeTranslation(0.25f, -0.10f, 3.0f);
    const Math::Mat4 farItem = MakeTranslation(0.20f, -0.05f, 7.0f);
    const GraphicsRHI::RenderTargetHandle colourTarget{3, 1};
    const GraphicsRHI::RenderTargetHandle depthTarget{0x8000'0000, 1};

    auto record = [&](bool nearFirst, std::vector<std::uint8_t>& outConstants) {
        auto graphics = std::make_unique<RecordingGraphicsDevice>();
        Renderer::SceneRenderer renderer;
        JET_CHECK(renderer.Initialize(*graphics, UsableSurface()));
        // The renderer opted into both halves of the depth behaviour; the
        // compare function is not its to choose and appears nowhere here.
        JET_CHECK(graphics->pipelineDesc.depthTest);
        JET_CHECK(graphics->pipelineDesc.depthWrite);

        RenderCore::RenderScene scene;
        RenderCore::RenderSceneBuilder builder(scene);
        builder.Begin();
        RenderCore::RenderView view{};
        builder.SetView(view);
        JET_CHECK(builder.AddItem(1, nearFirst ? nearItem : farItem));
        JET_CHECK(builder.AddItem(2, nearFirst ? farItem : nearItem));

        RecordingCommandList commandList;
        GraphicsRHI::FrameContext frame{1, 1, &commandList, colourTarget, depthTarget};
        JET_CHECK(renderer.Render(scene, frame));
        outConstants = graphics->lastUpdate;
        renderer.Shutdown();
        return commandList.records;
    };

    std::vector<std::uint8_t> nearFirstConstants;
    std::vector<std::uint8_t> farFirstConstants;
    const std::vector<CommandRecord> nearFirstStream = record(true, nearFirstConstants);
    const std::vector<CommandRecord> farFirstStream = record(false, farFirstConstants);

    JET_CHECK(!nearFirstStream.empty());
    JET_CHECK(SameStream(nearFirstStream, farFirstStream));

    // The clear carries this frame's depth target, so colour and depth are
    // reset together -- and a frame that lends no depth handle still clears.
    const CommandRecord& clear = nearFirstStream.front();
    JET_CHECK(clear.command == RecordedCommand::ClearRenderTarget);
    JET_CHECK(clear.renderTarget == colourTarget);
    JET_CHECK(clear.depthTarget == depthTarget);

    // Both items reached the GPU in both runs; only which slot each landed in
    // changed. That is the whole of the difference the description order makes.
    CheckScalar(BlobElem(nearFirstConstants, 1, 3, 2), 3.0f);
    CheckScalar(BlobElem(nearFirstConstants, 2, 3, 2), 7.0f);
    CheckScalar(BlobElem(farFirstConstants, 1, 3, 2), 7.0f);
    CheckScalar(BlobElem(farFirstConstants, 2, 3, 2), 3.0f);
}

JET_TEST("A depth-less frame clears colour only, and the clear says so") {
    RecordingGraphicsDevice graphics;
    Renderer::SceneRenderer renderer;
    JET_CHECK(renderer.Initialize(graphics, UsableSurface()));

    RenderCore::RenderScene scene;
    RenderCore::RenderSceneBuilder builder(scene);
    builder.Begin();

    RecordingCommandList commandList;
    // A frame with no depth resource -- the headless device's deliberate
    // state -- is a valid frame that renders, and its clear carries no depth.
    GraphicsRHI::FrameContext frame{1, 1, &commandList, GraphicsRHI::RenderTargetHandle{3, 1}};
    JET_CHECK(frame.IsValid());
    JET_CHECK(!frame.depthTarget.IsValid());
    JET_CHECK(renderer.Render(scene, frame));

    JET_CHECK(commandList.Count(RecordedCommand::ClearRenderTarget) == 1);
    JET_CHECK(!commandList.records.front().depthTarget.IsValid());

    renderer.Shutdown();
}

JET_TEST("A stale frame generation is rejected and renderer resources are released on shutdown") {
    RecordingGraphicsDevice graphics;
    Renderer::SceneRenderer renderer;
    JET_CHECK(renderer.Initialize(graphics, UsableSurface()));

    RenderCore::RenderScene scene;
    RecordingCommandList commandList;
    GraphicsRHI::FrameContext staleFrame{99, 1, &commandList, GraphicsRHI::RenderTargetHandle{3, 1}};
    JET_CHECK(!renderer.Render(scene, staleFrame));
    JET_CHECK(commandList.records.empty());

    renderer.Shutdown();
    // Both engine-owned buffers went back to the device before it shut down.
    JET_CHECK(graphics.destroyedBuffers.size() == 2);
}
