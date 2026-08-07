#include "TestFramework.h"

#include "BuiltinTriangle.h"
#include "FrameContext.h"
#include "ICommandList.h"
#include "IGraphicsDevice.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

using namespace JetEngine;

enum class RecordedCommand {
    SetRenderTarget,
    ClearRenderTarget,
    BindGraphicsPipeline,
    BindVertexBuffer,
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
};

class FakeCommandList final : public GraphicsRHI::ICommandList {
public:
    void SetRenderTarget(GraphicsRHI::RenderTargetHandle renderTarget) override
    {
        records.push_back({RecordedCommand::SetRenderTarget, renderTarget});
    }

    void ClearRenderTarget(GraphicsRHI::RenderTargetHandle renderTarget,
                           const GraphicsRHI::Color&) override
    {
        records.push_back({RecordedCommand::ClearRenderTarget, renderTarget});
    }

    void BindGraphicsPipeline(GraphicsRHI::PipelineHandle pipeline) override
    {
        CommandRecord record{RecordedCommand::BindGraphicsPipeline};
        record.pipeline = pipeline;
        records.push_back(record);
    }

    void BindVertexBuffer(GraphicsRHI::BufferHandle buffer, std::uint32_t stride,
                          std::uint64_t) override
    {
        CommandRecord record{RecordedCommand::BindVertexBuffer};
        record.buffer = buffer;
        record.stride = stride;
        records.push_back(record);
    }

    void Draw(std::uint32_t vertexCount, std::uint32_t firstVertex) override
    {
        CommandRecord record{RecordedCommand::Draw};
        record.vertexCount = vertexCount;
        record.firstVertex = firstVertex;
        records.push_back(record);
    }

    std::vector<CommandRecord> records;
};

class FakeGraphicsDevice final : public GraphicsRHI::IGraphicsDevice {
public:
    Core::RuntimeResult Initialize() override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult WaitIdle() override { return Core::RuntimeResult::Success(); }
    void Shutdown() noexcept override {}

    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc&) override
    {
        return Core::RuntimeResult::Success();
    }

    void UnloadRenderSurface(std::uint64_t) noexcept override {}

    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc& desc, const void* initialData,
                                     std::size_t initialDataSize,
                                     GraphicsRHI::BufferHandle& outBuffer) override
    {
        bufferDesc = desc;
        receivedInitialData = initialData != nullptr && initialDataSize == desc.byteSize;
        outBuffer = bufferHandle;
        return Core::RuntimeResult::Success();
    }

    void DestroyBuffer(GraphicsRHI::BufferHandle) noexcept override {}

    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc& desc,
                                               GraphicsRHI::PipelineHandle& outPipeline) override
    {
        pipelineDesc = desc;
        outPipeline = pipelineHandle;
        return Core::RuntimeResult::Success();
    }

    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle) noexcept override {}

    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t,
                                                  GraphicsRHI::FrameContext&) override
    {
        return {GraphicsRHI::FrameAcquireStatus::Skipped, Core::RuntimeResult::Success()};
    }

    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext&) override
    {
        return Core::RuntimeResult::Success();
    }

    void DiscardFrame(GraphicsRHI::FrameContext&) noexcept override {}

    const GraphicsRHI::BufferHandle bufferHandle{7, 1};
    const GraphicsRHI::PipelineHandle pipelineHandle{11, 1};
    GraphicsRHI::BufferDesc bufferDesc{};
    GraphicsRHI::GraphicsPipelineDesc pipelineDesc{};
    bool receivedInitialData{false};
};

JET_TEST("BuiltinTriangle records clear, bindings, and a three-vertex draw in order")
{
    FakeGraphicsDevice graphics;
    EngineRuntime::Private::BuiltinTriangle triangle;
    const GraphicsRHI::RenderSurfaceDesc surface{
        1280, 720, GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm, 2, 1};

    JET_CHECK(triangle.Initialize(graphics, surface));
    JET_CHECK(graphics.bufferDesc.IsValid());
    JET_CHECK(graphics.pipelineDesc.IsValid());
    JET_CHECK(graphics.receivedInitialData);

    FakeCommandList commandList;
    const GraphicsRHI::RenderTargetHandle renderTarget{3, 1};
    GraphicsRHI::FrameContext frame{surface.generation, 1, &commandList, renderTarget};

    JET_CHECK(triangle.Render(frame));
    JET_CHECK(commandList.records.size() == 4);
    JET_CHECK(commandList.records[0].command == RecordedCommand::ClearRenderTarget);
    JET_CHECK(commandList.records[0].renderTarget == renderTarget);
    JET_CHECK(commandList.records[1].command == RecordedCommand::BindGraphicsPipeline);
    JET_CHECK(commandList.records[1].pipeline == graphics.pipelineHandle);
    JET_CHECK(commandList.records[2].command == RecordedCommand::BindVertexBuffer);
    JET_CHECK(commandList.records[2].buffer == graphics.bufferHandle);
    JET_CHECK(commandList.records[2].stride == graphics.bufferDesc.stride);
    JET_CHECK(commandList.records[3].command == RecordedCommand::Draw);
    JET_CHECK(commandList.records[3].vertexCount == 3);
    JET_CHECK(commandList.records[3].firstVertex == 0);

    triangle.UnloadSurface(surface.generation);
    triangle.Shutdown();
}

} // namespace
