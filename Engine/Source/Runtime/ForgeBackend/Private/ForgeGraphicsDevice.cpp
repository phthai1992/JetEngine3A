#include "ForgeGraphicsDevice.h"

#if defined(ANDROID) && defined(JETENGINE_DEBUG)
#include "AndroidVulkanPresentDiagnostics.h"
#endif
#include "ForgeCommandList.h"
#include "ForgeDepthConvention.h"
#include "ForgeResourceRegistry.h"
#include "ForgeSurfaceBindingState.h"

#include "Common_3/Graphics/Interfaces/IGraphics.h"
#include "Common_3/Graphics/FSL/defaults.h"
#if JETENGINE_ENABLE_AUTOMATION
#include "Common_3/Application/Interfaces/IScreenshot.h"
#endif
#include "Common_3/OS/Interfaces/IOperatingSystem.h"
#include "Common_3/Resources/ResourceLoader/Interfaces/IResourceLoader.h"
#include "Common_3/Utilities/RingBuffer.h"

#include <algorithm>
#include <cstring>
#include <memory>

namespace JetEngine::ForgeBackend::Private {
namespace {

// The engine-side mirror of the PerFrame set the scene shader declares: one
// uniform buffer at binding 0, nothing else. Descriptor identity is set +
// binding through the shared default root signature, so this private
// declaration and the shader's SRT stay in step; the validating configuration
// additionally matches by name, so gSceneConstants must keep the shader's
// spelling. Constitution principle II: none of this machinery may leave
// ForgeBackend/Private.
BEGIN_SRT(SceneSrt)
    BEGIN_SRT_SET(PerFrame)
        DECL_CBUFFER(PerFrame, CBUFFER(SceneConstants), gSceneConstants)
    END_SRT_SET(PerFrame)
END_SRT(SceneSrt)

TinyImageFormat ToNativeFormat(GraphicsRHI::GraphicsFormat format) {
    switch (format) {
    case GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm: return TinyImageFormat_R8G8B8A8_UNORM;
    case GraphicsRHI::GraphicsFormat::B8G8R8A8Unorm: return TinyImageFormat_B8G8R8A8_UNORM;
    case GraphicsRHI::GraphicsFormat::R16G16Float: return TinyImageFormat_R16G16_SFLOAT;
    case GraphicsRHI::GraphicsFormat::R32G32Float: return TinyImageFormat_R32G32_SFLOAT;
    case GraphicsRHI::GraphicsFormat::R32G32B32Float: return TinyImageFormat_R32G32B32_SFLOAT;
    case GraphicsRHI::GraphicsFormat::R32G32B32A32Float: return TinyImageFormat_R32G32B32A32_SFLOAT;
    default: return TinyImageFormat_UNDEFINED;
    }
}

GraphicsRHI::GraphicsFormat FromNativeFormat(TinyImageFormat format) {
    if (format == TinyImageFormat_R8G8B8A8_UNORM || format == TinyImageFormat_R8G8B8A8_SRGB) {
        return GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
    }
    if (format == TinyImageFormat_B8G8R8A8_UNORM || format == TinyImageFormat_B8G8R8A8_SRGB) {
        return GraphicsRHI::GraphicsFormat::B8G8R8A8Unorm;
    }
    return GraphicsRHI::GraphicsFormat::Unknown;
}

Core::RuntimeResult GraphicsFailure(const char* stage, const char* message) {
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GraphicsFailure, stage, message);
}

} // namespace

class ForgeGraphicsDevice final : public GraphicsRHI::IGraphicsDevice {
public:
    ForgeGraphicsDevice() noexcept : commandList_(resources_) {}
    ~ForgeGraphicsDevice() override { Shutdown(); }

    Core::RuntimeResult Initialize() override {
        if (auto thread = binding_.ValidateOwnerThread("Graphics.Initialize"); !thread) {
            return thread;
        }
        if (renderer_) { return Core::RuntimeResult::Success(); }
        RendererDesc rendererDesc = {};
        initGPUConfiguration(rendererDesc.pExtendedSettings);
        initRenderer("JetEngineSandbox", &rendererDesc, &renderer_);
        if (!renderer_) {
#if defined(ANDROID)
            return GraphicsFailure("Graphics.Initialize",
                                   "The Forge could not initialize the Android Vulkan renderer.");
#elif defined(_WINDOWS)
            return GraphicsFailure("Graphics.Initialize",
                                   "The Forge could not initialize the Windows D3D12 renderer.");
#else
            return GraphicsFailure("Graphics.Initialize",
                                   "The Forge could not initialize the selected platform renderer.");
#endif
        }
#if defined(ANDROID) && defined(JETENGINE_DEBUG)
        ConfigureAndroidVulkanPresentDiagnostics();
#endif
        QueueDesc queueDesc = {};
        queueDesc.mType = QUEUE_TYPE_GRAPHICS;
        initQueue(renderer_, &queueDesc, &queue_);
        if (!queue_) { Shutdown(); return GraphicsFailure("Graphics.Queue", "The Forge could not create the graphics queue."); }
        GpuCmdRingDesc ringDesc = {};
        ringDesc.pQueue = queue_; ringDesc.mPoolCount = 2; ringDesc.mCmdPerPoolCount = 1; ringDesc.mAddSyncPrimitives = true;
        initGpuCmdRing(renderer_, &ringDesc, &commandRing_);
        initSemaphore(renderer_, &imageAcquired_);
        initResourceLoaderInterface(renderer_);
        RootSignatureDesc rootDesc = {};
        INIT_RS_DESC(rootDesc, "default.rootsig", "compute.rootsig");
        initRootSignature(renderer_, &rootDesc);
#if JETENGINE_ENABLE_AUTOMATION
        initScreenshotCapturer(renderer_, queue_, "JetEngineSandbox");
#endif
        initialized_ = true;
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult WaitIdle() override {
        if (queue_) { waitQueueIdle(queue_); }
        return Core::RuntimeResult::Success();
    }

    void Shutdown() noexcept override {
        if (!renderer_) {
            binding_.ResetAfterDependentResourcesAreGone();
            return;
        }
        if (queue_) { waitQueueIdle(queue_); }
        if (swapChain_) {
            // Shutdown without an unload still tears the generation down in
            // the same order: depth first, then the swapchain it matched.
            if (RenderTarget* depth = depthTargets_.ReleaseAny()) {
                removeRenderTarget(renderer_, depth);
            }
            removeSwapChain(renderer_, swapChain_);
            swapChain_ = nullptr;
            (void)binding_.CommitSurfaceUnload();
        }
        if (initialized_) {
#if JETENGINE_ENABLE_AUTOMATION
            exitScreenshotCapturer();
#endif
            exitRootSignature(renderer_);
            exitResourceLoaderInterface(renderer_);
            exitSemaphore(renderer_, imageAcquired_);
            exitGpuCmdRing(renderer_, &commandRing_);
        }
        if (queue_) { exitQueue(renderer_, queue_); queue_ = nullptr; }
        exitRenderer(renderer_); renderer_ = nullptr;
        exitGPUConfiguration();
        resources_.Clear(); initialized_ = false; surface_ = {};
        binding_.ResetAfterDependentResourcesAreGone();
    }

    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc& surface) override {
        if (auto bound = binding_.PrepareSurfaceLoad(); !bound) { return bound; }
        if (!renderer_ || !surface.HasDrawableExtent()) {
            return GraphicsFailure("LoadRenderSurface",
                                   "An initialized renderer and drawable extent are required.");
        }
        if (swapChain_) { return GraphicsFailure("LoadRenderSurface", "A render surface is already loaded."); }
        WindowHandle handle = {};
#if defined(ANDROID)
        handle.type = WINDOW_HANDLE_TYPE_ANDROID;
        handle.window = reinterpret_cast<ANativeWindow*>(binding_.WindowValue());
#elif defined(_WINDOWS)
        handle.type = WINDOW_HANDLE_TYPE_WIN32;
        handle.window = reinterpret_cast<HWND>(binding_.WindowValue());
#else
        return GraphicsFailure("LoadRenderSurface",
                               "The selected platform has no Forge window conversion.");
#endif
        SwapChainDesc desc = {};
        desc.mWindowHandle = handle;
        desc.mPresentQueueCount = 1;
        desc.ppPresentQueues = &queue_;
        desc.mWidth = surface.width;
        desc.mHeight = surface.height;
        desc.mImageCount = getRecommendedSwapchainImageCount(renderer_, &handle);
        desc.mColorFormat = getSupportedSwapchainFormat(renderer_, &desc, COLOR_SPACE_SDR_SRGB);
        desc.mColorSpace = COLOR_SPACE_SDR_SRGB;
        desc.mEnableVsync = false;
        addSwapChain(renderer_, &desc, &swapChain_);
        if (!swapChain_) { return GraphicsFailure("LoadRenderSurface", "The Forge could not create the swapchain."); }
        surface.colorFormat = FromNativeFormat(swapChain_->ppRenderTargets[0]->mFormat);
        surface.imageCount = swapChain_->mImageCount;
        if (!surface.IsUsable()) {
            removeSwapChain(renderer_, swapChain_);
            swapChain_ = nullptr;
            return GraphicsFailure("LoadRenderSurface",
                                   "The created swapchain has an unsupported format.");
        }
        // The depth target belongs to this surface generation, is created once
        // the swapchain it must match has succeeded, and never needs a
        // per-frame barrier: nothing presents or samples it, so it stays in
        // RESOURCE_STATE_DEPTH_WRITE for its whole life (research R2).
        RenderTarget* depthTarget = nullptr;
        const RenderTargetDesc depthDesc = MakeDepthTargetDesc(surface.width, surface.height);
        addRenderTarget(renderer_, &depthDesc, &depthTarget);
        if (!depthTarget || !depthTargets_.Track(surface.generation, depthTarget)) {
            if (depthTarget) { removeRenderTarget(renderer_, depthTarget); }
            removeSwapChain(renderer_, swapChain_);
            swapChain_ = nullptr;
            return GraphicsFailure("LoadRenderSurface",
                                   "The Forge could not create the surface depth target.");
        }
        surface_ = surface;
        if (auto committed = binding_.CommitSurfaceLoad(); !committed) {
            DestroySurfaceDepthTarget(surface.generation);
            removeSwapChain(renderer_, swapChain_);
            swapChain_ = nullptr;
            surface_ = {};
            return committed;
        }
        return Core::RuntimeResult::Success();
    }

    void UnloadRenderSurface(std::uint64_t generation) noexcept override {
        if (!binding_.ValidateOwnerThread("ForgeSurface.Unload")) { return; }
        if (!swapChain_ || generation != surface_.generation) { return; }
        waitQueueIdle(queue_);
        // Before the swapchain, under the same queue-idle wait: the depth
        // target dies with the generation that created it, so no generation's
        // resources outlive it.
        DestroySurfaceDepthTarget(generation);
        removeSwapChain(renderer_, swapChain_);
        swapChain_ = nullptr; surface_ = {};
        (void)binding_.CommitSurfaceUnload();
    }

    Core::RuntimeResult BindApplicationWindow(std::uintptr_t window) {
        return binding_.Bind(window, initialized_);
    }

    Core::RuntimeResult ClearApplicationWindow() { return binding_.Clear(); }

    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc& desc, const void* initialData,
                                     std::size_t initialDataSize, GraphicsRHI::BufferHandle& outBuffer) override {
        if (desc.usage == GraphicsRHI::BufferUsage::Uniform) {
            return CreateUniformBuffer(desc, initialData, initialDataSize, outBuffer);
        }
        if (!desc.IsValid() || !initialData || initialDataSize != desc.byteSize) {
            return GraphicsFailure("Graphics.CreateBuffer", "The vertex-buffer descriptor or initial data is invalid.");
        }
        Buffer* native = nullptr;
        BufferLoadDesc load = {};
        load.mDesc.mDescriptors = DESCRIPTOR_TYPE_VERTEX_BUFFER;
        load.mDesc.mMemoryUsage = RESOURCE_MEMORY_USAGE_GPU_ONLY;
        load.mDesc.mSize = desc.byteSize;
        load.pData = initialData;
        load.ppBuffer = &native;
        addResource(&load, nullptr);
        waitForAllResourceLoads();
        if (!native) { return GraphicsFailure("Graphics.CreateBuffer", "The Forge vertex-buffer upload failed."); }
        outBuffer = resources_.AddBuffer(native);
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult UpdateBuffer(GraphicsRHI::BufferHandle buffer, const void* data,
                                     std::size_t byteSize) override {
        // The rejection rules live in the registry so they are testable
        // without a live renderer; the device only performs the copy.
        if (auto valid = resources_.ValidateBufferUpdate(buffer, data, byteSize); !valid) {
            return valid;
        }
        Buffer* native = resources_.ResolveUniform(buffer, frameInFlightIndex_);
        if (!native) {
            return GraphicsFailure("Graphics.UpdateBuffer",
                                   "No per-frame buffer instance exists for the current frame.");
        }
        // AcquireFrame already waited on this ring slot's fence, so the GPU is
        // done reading this instance; the copy completes before return and
        // the caller's bytes are never retained.
        BufferUpdateDesc update = {native};
        beginUpdateResource(&update);
        std::memcpy(update.pMappedData, data, byteSize);
        endUpdateResource(&update);
        return Core::RuntimeResult::Success();
    }

    void DestroyBuffer(GraphicsRHI::BufferHandle buffer) noexcept override {
        ForgeResourceRegistry::RemovedBuffer removed{};
        if (!resources_.Remove(buffer, removed)) { return; }
        for (std::uint32_t frame = 0; frame < removed.frameCount; ++frame) {
            if (removed.frames[frame]) { removeResource(removed.frames[frame]); }
        }
        if (removed.descriptorSet) { removeDescriptorSet(renderer_, removed.descriptorSet); }
    }

    // One native buffer per frame in flight, plus the descriptor set created
    // once and filled once per frame index right here at creation -- load
    // time, never per frame and never per draw (research R2).
    Core::RuntimeResult CreateUniformBuffer(const GraphicsRHI::BufferDesc& desc,
                                            const void* initialData, std::size_t initialDataSize,
                                            GraphicsRHI::BufferHandle& outBuffer) {
        if (!renderer_) {
            return GraphicsFailure("Graphics.CreateBuffer",
                                   "An initialized renderer is required for a uniform buffer.");
        }
        if (!desc.IsValid() || desc.memoryUsage != GraphicsRHI::MemoryUsage::CpuToGpu) {
            return GraphicsFailure("Graphics.CreateBuffer",
                                   "A uniform buffer requires a valid descriptor and CpuToGpu memory.");
        }
        if (initialData && initialDataSize != desc.byteSize) {
            return GraphicsFailure("Graphics.CreateBuffer",
                                   "Uniform-buffer initial data must match the declared size.");
        }
        Buffer* frames[kFramesInFlight] = {};
        bool allCreated = true;
        for (std::uint32_t frame = 0; frame < kFramesInFlight; ++frame) {
            BufferLoadDesc load = {};
            load.mDesc.mDescriptors = DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            load.mDesc.mMemoryUsage = RESOURCE_MEMORY_USAGE_CPU_TO_GPU;
            load.mDesc.mFlags = BUFFER_CREATION_FLAG_PERSISTENT_MAP_BIT;
            load.mDesc.mSize = desc.byteSize;
            load.pData = initialData;
            load.ppBuffer = &frames[frame];
            addResource(&load, nullptr);
            if (!frames[frame]) { allCreated = false; }
        }
        waitForAllResourceLoads();
        if (!allCreated) {
            for (Buffer* created : frames) {
                if (created) { removeResource(created); }
            }
            return GraphicsFailure("Graphics.CreateBuffer",
                                   "The Forge uniform-buffer allocation failed.");
        }
        DescriptorSet* descriptorSet = nullptr;
        DescriptorSetDesc setDesc = SRT_SET_DESC(SceneSrt, PerFrame, kFramesInFlight, 0);
        addDescriptorSet(renderer_, &setDesc, &descriptorSet);
        if (!descriptorSet) {
            for (Buffer* created : frames) { removeResource(created); }
            return GraphicsFailure("Graphics.CreateBuffer",
                                   "The Forge per-frame descriptor set could not be created.");
        }
        for (std::uint32_t frame = 0; frame < kFramesInFlight; ++frame) {
            DescriptorData param = {};
            param.mIndex = SRT_RES_IDX(SceneSrt, PerFrame, gSceneConstants);
            param.ppBuffers = &frames[frame];
            updateDescriptorSet(renderer_, frame, descriptorSet, 1, &param);
        }
        outBuffer = resources_.AddUniformBuffer(frames, descriptorSet, desc.byteSize);
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc& desc,
                                               GraphicsRHI::PipelineHandle& outPipeline) override {
        if (!desc.IsValid() || !swapChain_) { return GraphicsFailure("Graphics.CreatePipeline", "A valid descriptor and loaded surface are required."); }
        Shader* shader = nullptr;
        ShaderLoadDesc shaderDesc = {};
        shaderDesc.mVert.pFileName = desc.vertexShader.c_str();
        shaderDesc.mFrag.pFileName = desc.fragmentShader.c_str();
        addShader(renderer_, &shaderDesc, &shader);
        if (!shader) { return GraphicsFailure("Graphics.CreatePipeline", "The Forge could not load the requested shaders."); }

        VertexLayout layout = {};
        layout.mBindingCount = 1;
        layout.mBindings[0].mStride = desc.vertexStride;
        layout.mAttribCount = desc.vertexAttributeCount;
        for (std::uint32_t index = 0; index < desc.vertexAttributeCount; ++index) {
            layout.mAttribs[index].mSemantic = desc.vertexAttributes[index].location == 0
                                                    ? SEMANTIC_POSITION
                                                    : SEMANTIC_COLOR;
            layout.mAttribs[index].mFormat = ToNativeFormat(desc.vertexAttributes[index].format);
            layout.mAttribs[index].mBinding = 0;
            layout.mAttribs[index].mLocation = desc.vertexAttributes[index].location;
            layout.mAttribs[index].mOffset = desc.vertexAttributes[index].offset;
        }
        TinyImageFormat format = swapChain_->ppRenderTargets[0]->mFormat;
        RasterizerStateDesc rasterizer = {};
        rasterizer.mCullMode = CULL_MODE_NONE;
        // Borrowed by the description below until addPipeline returns, so it
        // must outlive the call -- hence a local, not a temporary inside the
        // translation.
        DepthStateDesc depthState = {};
        PipelineDesc pipelineDesc = {};
        pipelineDesc.mType = PIPELINE_TYPE_GRAPHICS;
        // Vulkan needs the PerFrame set layout declared at pipeline creation;
        // on Direct3D 12 this expands to nothing (the shared root signature
        // already carries it). Every engine pipeline consumes the same scene
        // PerFrame set today; a second layout arrives with a second set.
        PIPELINE_LAYOUT_DESC(pipelineDesc, NULL, SRT_LAYOUT_DESC(SceneSrt, PerFrame), NULL, NULL);
        auto& graphics = pipelineDesc.mGraphicsDesc;
        graphics.mPrimitiveTopo = PRIMITIVE_TOPO_TRI_LIST;
        graphics.mRenderTargetCount = 1;
        graphics.pColorFormats = &format;
        graphics.mSampleCount = SAMPLE_COUNT_1;
        graphics.pShaderProgram = shader;
        graphics.pVertexLayout = &layout;
        graphics.pRasterizerState = &rasterizer;
        // The engine's depth convention, applied to a description that opted
        // in. A colour-only description leaves the pipeline exactly as it is
        // today: null depth state, unset depth format (research R3).
        ApplyDepthConvention(desc, graphics, depthState);
        Pipeline* pipeline = nullptr;
        addPipeline(renderer_, &pipelineDesc, &pipeline);
        if (!pipeline) { removeShader(renderer_, shader); return GraphicsFailure("Graphics.CreatePipeline", "The Forge could not create the requested graphics pipeline."); }
        outPipeline = resources_.AddPipeline(pipeline, shader);
        return Core::RuntimeResult::Success();
    }

    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle pipeline) noexcept override {
        Shader* shader = nullptr;
        if (Pipeline* native = resources_.Remove(pipeline, shader)) { removePipeline(renderer_, native); }
        if (shader) { removeShader(renderer_, shader); }
    }

    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t frameNumber,
                                                  GraphicsRHI::FrameContext& outFrame) override {
        outFrame.Invalidate();
        if (!swapChain_ || !surface_.IsUsable()) {
            return {GraphicsRHI::FrameAcquireStatus::Skipped, Core::RuntimeResult::Success()};
        }
        acquireNextImage(renderer_, swapChain_, imageAcquired_, nullptr, &imageIndex_);
        currentRingElement_ = getNextGpuCmdRingElement(&commandRing_, true, 1);
        // Mirrors the ring's own round-robin exactly: one advance per acquire.
        // This is the slot whose fence is waited below, so it is the only
        // uniform-buffer instance the CPU may safely rewrite this frame.
        frameInFlightIndex_ = acquireCount_ % kFramesInFlight;
        ++acquireCount_;
        FenceStatus status = FENCE_STATUS_COMPLETE;
        getFenceStatus(renderer_, currentRingElement_.pFence, &status);
        if (status == FENCE_STATUS_INCOMPLETE) { waitForFences(renderer_, 1, &currentRingElement_.pFence); }
        resetCmdPool(renderer_, currentRingElement_.pCmdPool);
        currentCommand_ = currentRingElement_.pCmds[0];
        beginCmd(currentCommand_);
        currentTarget_ = swapChain_->ppRenderTargets[imageIndex_];
        RenderTargetBarrier barrier = {currentTarget_, RESOURCE_STATE_PRESENT, RESOURCE_STATE_RENDER_TARGET};
        cmdResourceBarrier(currentCommand_, 0, nullptr, 0, nullptr, 1, &barrier);
        const auto targetHandle = GraphicsRHI::RenderTargetHandle{imageIndex_, static_cast<std::uint32_t>(surface_.generation)};
        // The depth target needs no barrier here: it never leaves
        // RESOURCE_STATE_DEPTH_WRITE, because nothing presents or samples it
        // (research R2). Its handle carries the same surface generation as the
        // colour handle, so stale-frame rejection covers both alike.
        const auto depthHandle = depthTargets_.Handle();
        commandList_.Begin(currentCommand_, currentTarget_, targetHandle, depthTargets_.Target(),
                           depthHandle, surface_.width, surface_.height, frameInFlightIndex_);
        outFrame = {surface_.generation, frameNumber, &commandList_, targetHandle, depthHandle};
        return {GraphicsRHI::FrameAcquireStatus::Ready, Core::RuntimeResult::Success()};
    }

    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext& frame) override {
        if (!frame.IsValid() || frame.surfaceGeneration != surface_.generation || !currentCommand_) {
            return GraphicsFailure("Graphics.SubmitFrame", "The frame lease is invalid or stale.");
        }
        cmdBindRenderTargets(currentCommand_, nullptr);
        RenderTargetBarrier barrier = {currentTarget_, RESOURCE_STATE_RENDER_TARGET, RESOURCE_STATE_PRESENT};
        cmdResourceBarrier(currentCommand_, 0, nullptr, 0, nullptr, 1, &barrier);
        endCmd(currentCommand_);
        Semaphore* signal = currentRingElement_.pSemaphore;
        QueueSubmitDesc submit = {};
        submit.mCmdCount = 1; submit.ppCmds = &currentCommand_; submit.pSignalFence = currentRingElement_.pFence;
        submit.mWaitSemaphoreCount = 1; submit.ppWaitSemaphores = &imageAcquired_;
        submit.mSignalSemaphoreCount = 1; submit.ppSignalSemaphores = &signal;
        queueSubmit(queue_, &submit);
        QueuePresentDesc present = {};
        present.pSwapChain = swapChain_; present.mIndex = static_cast<std::uint8_t>(imageIndex_);
        present.mWaitSemaphoreCount = 1; present.ppWaitSemaphores = &signal;
        queuePresent(queue_, &present);
        commandList_.End(); currentCommand_ = nullptr; currentTarget_ = nullptr; frame.Invalidate();
        return Core::RuntimeResult::Success();
    }

    void DiscardFrame(GraphicsRHI::FrameContext& frame) noexcept override {
        if (currentCommand_) { cmdBindRenderTargets(currentCommand_, nullptr); endCmd(currentCommand_); }
        commandList_.End(); currentCommand_ = nullptr; currentTarget_ = nullptr; frame.Invalidate();
    }

#if JETENGINE_ENABLE_AUTOMATION
    bool RequestScreenshot(const std::string& name) {
        if (!initialized_ || name.empty()) { return false; }
        requestScreenshotCapture(name.c_str());
        return true;
    }
#endif

private:
    // Destroys the named generation's depth target, if it is the live one. A
    // stale generation destroys nothing, exactly as a stale unload does.
    void DestroySurfaceDepthTarget(std::uint64_t generation) noexcept {
        if (RenderTarget* depth = depthTargets_.Untrack(generation)) {
            removeRenderTarget(renderer_, depth);
        }
    }

    ForgeSurfaceBindingState binding_;
    Renderer* renderer_ = nullptr;
    Queue* queue_ = nullptr;
    GpuCmdRing commandRing_{};
    GpuCmdRingElement currentRingElement_{};
    Semaphore* imageAcquired_ = nullptr;
    SwapChain* swapChain_ = nullptr;
    ForgeSurfaceDepthTargets depthTargets_;
    Cmd* currentCommand_ = nullptr;
    RenderTarget* currentTarget_ = nullptr;
    std::uint32_t imageIndex_ = 0;
    std::uint32_t frameInFlightIndex_ = 0;
    std::uint64_t acquireCount_ = 0;
    GraphicsRHI::RenderSurfaceDesc surface_{};
    ForgeResourceRegistry resources_;
    ForgeCommandList commandList_;
    bool initialized_ = false;
};

} // namespace JetEngine::ForgeBackend::Private

namespace JetEngine::ForgeBackend {

std::unique_ptr<GraphicsRHI::IGraphicsDevice> CreateForgeGraphicsDevice() {
    return std::make_unique<Private::ForgeGraphicsDevice>();
}

Core::RuntimeResult BindForgeApplicationWindow(GraphicsRHI::IGraphicsDevice& device,
                                               std::uintptr_t applicationWindow) {
    auto* forge = dynamic_cast<Private::ForgeGraphicsDevice*>(&device);
    if (!forge) {
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::InvalidArgument, "ForgeSurface.Bind",
            "The graphics device is not a ForgeBackend device.");
    }
    return forge->BindApplicationWindow(applicationWindow);
}

Core::RuntimeResult ClearForgeApplicationWindow(GraphicsRHI::IGraphicsDevice& device) {
    auto* forge = dynamic_cast<Private::ForgeGraphicsDevice*>(&device);
    if (!forge) {
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::InvalidArgument, "ForgeSurface.Clear",
            "The graphics device is not a ForgeBackend device.");
    }
    return forge->ClearApplicationWindow();
}

#if JETENGINE_ENABLE_AUTOMATION
bool RequestForgeScreenshot(GraphicsRHI::IGraphicsDevice& device, const std::string& captureName) {
    auto* forge = dynamic_cast<Private::ForgeGraphicsDevice*>(&device);
    return forge && forge->RequestScreenshot(captureName);
}
#endif

} // namespace JetEngine::ForgeBackend
