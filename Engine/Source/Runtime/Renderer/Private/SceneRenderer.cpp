#include "SceneRenderer.h"

#include "ICommandList.h"
#include "SceneConstants.h"

#include <array>

namespace JetEngine::Renderer {
namespace {

// The sample geometry, moved verbatim from the deleted
// EngineRuntime::Private::BuiltinTriangle. It remains the last of the
// built-in-triangle arrangement (ADR-0007's recorded debt): it leaves when an
// asset path lets a game supply drawable content instead.
struct TriangleVertex final { float x; float y; float red; float green; float blue; };
// One colour per corner rather than one flat colour for the whole shape. Every
// item is drawn from this one buffer, so two overlapping items are the same
// colour at the same corner but not at the same point on screen: the item that
// wins an overlap is the one whose gradient survives there. A single flat
// colour makes the union of two overlapping opaque items identical whichever
// one wins, which would leave the visual reference unable to show occlusion at
// all.
constexpr std::array<TriangleVertex, 3> Vertices{{
    {0.0F, 0.65F, 1.0F, 0.0F, 0.0F},
    {0.60F, -0.55F, 0.0F, 1.0F, 0.0F},
    {-0.60F, -0.55F, 0.0F, 0.0F, 1.0F},
}};

constexpr GraphicsRHI::Color ClearColor{0.025F, 0.045F, 0.09F, 1.0F};

} // namespace

struct SceneRenderer::Constants final : Private::SceneConstants {};

SceneRenderer::SceneRenderer() = default;

SceneRenderer::~SceneRenderer() { Shutdown(); }

Core::RuntimeResult SceneRenderer::Initialize(GraphicsRHI::IGraphicsDevice& device,
                                              const GraphicsRHI::RenderSurfaceDesc& surface) {
    if (device_) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "Renderer.SceneRenderer.Initialize",
                                            "Scene renderer is already initialized.");
    }
    device_ = &device;
    constants_ = std::make_unique<Constants>();

    GraphicsRHI::BufferDesc vertexDesc{};
    vertexDesc.byteSize = sizeof(Vertices);
    vertexDesc.stride = sizeof(TriangleVertex);
    auto result = device_->CreateBuffer(vertexDesc, Vertices.data(), sizeof(Vertices), vertexBuffer_);
    if (!result) { Shutdown(); return result; }

    GraphicsRHI::BufferDesc constantsDesc{};
    constantsDesc.byteSize = sizeof(Private::SceneConstants);
    constantsDesc.stride = sizeof(Private::SceneConstants);
    constantsDesc.usage = GraphicsRHI::BufferUsage::Uniform;
    constantsDesc.memoryUsage = GraphicsRHI::MemoryUsage::CpuToGpu;
    result = device_->CreateBuffer(constantsDesc, nullptr, 0, sceneConstants_);
    if (!result) { Shutdown(); return result; }

    result = LoadSurface(surface);
    if (!result) { Shutdown(); }
    return result;
}

Core::RuntimeResult SceneRenderer::LoadSurface(const GraphicsRHI::RenderSurfaceDesc& surface) {
    if (!device_ || !vertexBuffer_.IsValid() || !surface.IsUsable()) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Renderer.SceneRenderer.LoadSurface",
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
    // Opaque scene items resolve by distance, not by description order: this
    // pipeline both compares against and records depth. The compare function
    // belongs to the engine's depth convention and is deliberately not
    // something a pipeline description can name.
    pipelineDesc.depthTest = true;
    pipelineDesc.depthWrite = true;
    auto result = device_->CreateGraphicsPipeline(pipelineDesc, pipeline_);
    if (result) { surfaceGeneration_ = surface.generation; }
    return result;
}

void SceneRenderer::UnloadSurface(std::uint64_t surfaceGeneration) noexcept {
    if (!device_ || surfaceGeneration != surfaceGeneration_) { return; }
    if (pipeline_.IsValid()) { device_->DestroyGraphicsPipeline(pipeline_); pipeline_ = {}; }
    surfaceGeneration_ = 0;
}

Core::RuntimeResult SceneRenderer::Render(const RenderCore::RenderScene& scene,
                                          GraphicsRHI::FrameContext& frame) {
    if (!frame.IsValid() || frame.surfaceGeneration != surfaceGeneration_ || !pipeline_.IsValid()) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "Renderer.SceneRenderer.Render",
                                            "Frame and pipeline surface generations must match.");
    }
    // Colour and depth clear together, in the one bind the render pass already
    // needs. A frame that lends no depth target -- the headless host's -- clears
    // exactly as it did before.
    frame.commandList->ClearRenderTarget(frame.renderTarget, ClearColor, frame.depthTarget);

    // An empty snapshot -- no drawable entities, or a frame whose viewpoint
    // could not be resolved -- clears and draws nothing, by contract.
    const std::size_t itemCount =
        scene.items.size() < RenderCore::kMaxItems ? scene.items.size() : RenderCore::kMaxItems;
    if (itemCount == 0) { return Core::RuntimeResult::Success(); }

    // projection * view, composed once per frame -- the column-vector order
    // the pinned math library uses. SceneRendererTests asserts this product
    // against a CPU-computed expectation, because nothing else pins the
    // shader-side multiplication order.
    constants_->viewProjection = scene.view.projection * scene.view.view;
    for (std::size_t item = 0; item < itemCount; ++item) {
        constants_->world[item] = scene.items[item].world;
    }
    auto result = device_->UpdateBuffer(sceneConstants_, constants_.get(),
                                        sizeof(Private::SceneConstants));
    if (!result) { return result; }

    frame.commandList->BindGraphicsPipeline(pipeline_);
    frame.commandList->BindConstantBuffer(sceneConstants_);
    frame.commandList->BindVertexBuffer(vertexBuffer_, sizeof(TriangleVertex), 0);
    frame.commandList->Draw(3, 0, static_cast<std::uint32_t>(itemCount));
    return Core::RuntimeResult::Success();
}

void SceneRenderer::Shutdown() noexcept {
    if (!device_) { return; }
    if (pipeline_.IsValid()) { device_->DestroyGraphicsPipeline(pipeline_); pipeline_ = {}; }
    if (sceneConstants_.IsValid()) { device_->DestroyBuffer(sceneConstants_); sceneConstants_ = {}; }
    if (vertexBuffer_.IsValid()) { device_->DestroyBuffer(vertexBuffer_); vertexBuffer_ = {}; }
    constants_.reset();
    surfaceGeneration_ = 0;
    device_ = nullptr;
}

} // namespace JetEngine::Renderer
