#include "BuiltinTriangle.h"

#include "ICommandList.h"

#include <array>

namespace JetEngine::EngineRuntime::Private {
namespace {

struct TriangleVertex final { float x; float y; float red; float green; float blue; };
constexpr std::array<TriangleVertex, 3> Vertices{{
    {0.0F, 0.65F, 1.0F, 0.0F, 0.0F},
    {0.60F, -0.55F, 1.0F, 0.0F, 0.0F},
    {-0.60F, -0.55F, 1.0F, 0.0F, 0.0F},
}};

} // namespace

BuiltinTriangle::~BuiltinTriangle() { Shutdown(); }

Core::RuntimeResult BuiltinTriangle::Initialize(GraphicsRHI::IGraphicsDevice& device,
                                                const GraphicsRHI::RenderSurfaceDesc& surface) {
    if (device_) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "EngineRuntime.BuiltinTriangle.Initialize",
                                            "Builtin triangle is already initialized.");
    }
    device_ = &device;
    GraphicsRHI::BufferDesc bufferDesc{};
    bufferDesc.byteSize = sizeof(Vertices);
    bufferDesc.stride = sizeof(TriangleVertex);
    auto result = device_->CreateBuffer(bufferDesc, Vertices.data(), sizeof(Vertices), vertexBuffer_);
    if (!result) { device_ = nullptr; return result; }
    result = LoadSurface(surface);
    if (!result) { Shutdown(); }
    return result;
}

Core::RuntimeResult BuiltinTriangle::LoadSurface(const GraphicsRHI::RenderSurfaceDesc& surface) {
    if (!device_ || !vertexBuffer_.IsValid() || !surface.IsUsable()) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "EngineRuntime.BuiltinTriangle.LoadSurface",
                                            "A device, vertex buffer, and usable surface are required.");
    }
    if (pipeline_.IsValid()) { device_->DestroyGraphicsPipeline(pipeline_); pipeline_ = {}; }

    GraphicsRHI::GraphicsPipelineDesc pipelineDesc{};
    pipelineDesc.vertexShader = "Triangle.vert";
    pipelineDesc.fragmentShader = "Triangle.frag";
    pipelineDesc.colorFormat = surface.colorFormat;
    pipelineDesc.vertexStride = sizeof(TriangleVertex);
    pipelineDesc.vertexAttributes[0] = {0, GraphicsRHI::GraphicsFormat::R32G32Float, 0};
    pipelineDesc.vertexAttributes[1] = {
        1, GraphicsRHI::GraphicsFormat::R32G32B32Float,
        static_cast<std::uint32_t>(sizeof(float) * 2)};
    pipelineDesc.vertexAttributeCount = 2;
    auto result = device_->CreateGraphicsPipeline(pipelineDesc, pipeline_);
    if (result) { surfaceGeneration_ = surface.generation; }
    return result;
}

void BuiltinTriangle::UnloadSurface(std::uint64_t surfaceGeneration) noexcept {
    if (!device_ || surfaceGeneration != surfaceGeneration_) { return; }
    if (pipeline_.IsValid()) { device_->DestroyGraphicsPipeline(pipeline_); pipeline_ = {}; }
    surfaceGeneration_ = 0;
}

Core::RuntimeResult BuiltinTriangle::Render(GraphicsRHI::FrameContext& frame) {
    if (!frame.IsValid() || frame.surfaceGeneration != surfaceGeneration_ || !pipeline_.IsValid()) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "EngineRuntime.BuiltinTriangle.Render",
                                            "Frame and pipeline surface generations must match.");
    }
    constexpr GraphicsRHI::Color ClearColor{0.025F, 0.045F, 0.09F, 1.0F};
    frame.commandList->ClearRenderTarget(frame.renderTarget, ClearColor);
    frame.commandList->BindGraphicsPipeline(pipeline_);
    frame.commandList->BindVertexBuffer(vertexBuffer_, sizeof(TriangleVertex), 0);
    frame.commandList->Draw(3, 0);
    return Core::RuntimeResult::Success();
}

void BuiltinTriangle::Shutdown() noexcept {
    if (!device_) { return; }
    if (pipeline_.IsValid()) { device_->DestroyGraphicsPipeline(pipeline_); pipeline_ = {}; }
    if (vertexBuffer_.IsValid()) { device_->DestroyBuffer(vertexBuffer_); vertexBuffer_ = {}; }
    surfaceGeneration_ = 0;
    device_ = nullptr;
}

} // namespace JetEngine::EngineRuntime::Private
