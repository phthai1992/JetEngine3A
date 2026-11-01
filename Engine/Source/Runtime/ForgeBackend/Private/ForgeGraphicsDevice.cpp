#include "ForgeGraphicsDevice.h"

#if defined(ANDROID) && defined(JETENGINE_DEBUG)
#include "AndroidVulkanPresentDiagnostics.h"
#endif
#include "ForgeCommandList.h"
#include "ForgeDepthConvention.h"
#include "ForgeResourceRegistry.h"
#include "ForgeSurfaceBindingState.h"
#include "NativeGpuQueue.h"
#include "ForgeUploadService.h"
#include "GpuTimestampTelemetry.h"
#include "ForgeBindingRegistry.h"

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
#include <cstdio>
#include <exception>
#include <thread>
#include <chrono>
#if defined(ANDROID)
#include <android/native_window.h>
#endif

// Pinned graphics implementation query (not a public Runtime interface).
// It uses the same native creation descriptor to obtain allocation requirements
// before dedicated buffer allocation. Confined to the graphics translator.
extern "C" void getBufferSizeAlign(Renderer*,const BufferDesc*,ResourceSizeAlign*);

namespace JetEngine::ForgeBackend::Private {
namespace {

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
GpuUseLimits CurrentGpuLimits(){
    GpuUseLimits limits;
#if defined(ANDROID)
    limits.allocationBytes=128ULL*1024*1024;limits.retirementBytes=32ULL*1024*1024;limits.uploadBytesPerFrame=4ULL*1024*1024;
#endif
    return limits;
}

} // namespace

class ForgeGraphicsDevice final : public GraphicsRHI::IGraphicsDevice {
public:
    explicit ForgeGraphicsDevice(std::uint64_t epoch) : resources_(epoch,CurrentGpuLimits()),commandList_(resources_) {}
    ~ForgeGraphicsDevice() override { Shutdown(); }

    Core::RuntimeResult Initialize() override {
        if (auto thread = binding_.ValidateOwnerThread("Graphics.Initialize"); !thread) {
            return thread;
        }
        if (renderer_) { return Core::RuntimeResult::Success(); }
        if(epochClosed_)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidTransition,"Graphics.DeviceEpoch");
        if(!resources_.Epoch())return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Graphics.DeviceEpoch");
        RendererDesc rendererDesc = {};
        initGPUConfiguration(rendererDesc.pExtendedSettings);
        initRenderer("JetEngine", &rendererDesc, &renderer_);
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
        gpuTelemetry_.Initialize(renderer_,queue_);
        GpuCmdRingDesc ringDesc = {};
        ringDesc.pQueue = queue_; ringDesc.mPoolCount = 2; ringDesc.mCmdPerPoolCount = 1; ringDesc.mAddSyncPrimitives = true;
        initGpuCmdRing(renderer_, &ringDesc, &commandRing_);
        ringInitialized_=true;
        for(auto& semaphore:imageAcquired_)initSemaphore(renderer_, &semaphore);
        initResourceLoaderInterface(renderer_);
        RootSignatureDesc rootDesc = {};
        INIT_RS_DESC(rootDesc, "default.rootsig", "compute.rootsig");
        initRootSignature(renderer_, &rootDesc);
#if JETENGINE_ENABLE_AUTOMATION
        initScreenshotCapturer(renderer_, queue_, "JetEngineSandbox");
#endif
        initialized_ = true;
        health_=GraphicsRHI::DeviceHealth::Ready;
        GpuUploadLimits uploadLimits;
#if defined(ANDROID)
        uploadLimits.copyBytes=16ULL*1024*1024;
#endif
        uploads_=std::make_unique<ForgeUploadService>(resources_,CurrentGpuLimits(),uploadLimits);
        if(auto ready=uploads_->Initialize(renderer_,queue_);!ready){Shutdown();return ready;}
        bindings_=std::make_unique<ForgeBindingRegistry>(renderer_,resources_);commandList_.SetBindingRegistry(bindings_.get());
        if(resources_.MetadataBytes()+ForgeBindingRegistry::MetadataBytes()+sizeof(ForgeUploadService)+sizeof(*this)>8ULL*1024*1024){Shutdown();return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::CapacityExceeded,"Graphics.Metadata");}
        return Core::RuntimeResult::Success();
    }

    std::uint64_t DeviceEpoch() const noexcept override{return resources_.Epoch();}
    GraphicsRHI::DeviceHealth Health() const noexcept override{return health_;}
    Core::RuntimeResult QueryResourceStats(GraphicsRHI::GraphicsResourceStats& output)const override{
        const auto gpu=resources_.Usage().Stats();GraphicsRHI::GraphicsResourceStats stats;
        stats.allocatedBytes=gpu.allocatedBytes;stats.residentBytes=gpu.residentBytes;stats.uploadingBytes=gpu.uploadingBytes;stats.retiringBytes=gpu.retiringBytes;stats.reservedBytes=gpu.reservedBytes;
        stats.peakAllocatedBytes=gpu.peakAllocatedBytes;stats.peakRetiringBytes=gpu.peakRetiringBytes;stats.uploadBytesThisFrame=gpu.uploadBytesThisFrame;
        stats.submittedSerial=resources_.Usage().LastSubmittedSerial();stats.completedSerial=resources_.Usage().CompletedSerial();stats.resources=gpu.resources;
        stats.metadataBytes=resources_.MetadataBytes()+sizeof(*this)+(bindings_?ForgeBindingRegistry::MetadataBytes():0)+(uploads_?sizeof(ForgeUploadService):0);
        if(uploads_){const auto cpu=uploads_->Stats();stats.cpuUploadCopyBytes=cpu.copyBytes;stats.peakCpuUploadCopyBytes=cpu.peakCopyBytes;stats.pendingUploads=cpu.pending;stats.cpuMappedStagingBytes=uploads_->MappedStagingBytes();}
        output=stats;return Core::RuntimeResult::Success();
    }
    GraphicsRHI::GraphicsCapabilities Capabilities()const noexcept override{
        if(!initialized_||!bindings_||!uploads_||health_!=GraphicsRHI::DeviceHealth::Ready)return {};
        GraphicsRHI::GraphicsCapabilities result;result.indexedDraws=result.texturesRGBA8=result.samplers=result.bindingSets=result.trackedUploads=true;
        result.uniformAlignment=renderer_->pGpu->mUniformBufferAlignment;result.maxUniformBytes=16384;result.maxUploadBytes=CurrentGpuLimits().uploadBytesPerFrame;
#if defined(VULKAN)
        result.uploadAlignment=4;
#else
        result.uploadAlignment=512;
#endif
        result.bindingGroupsMask=15;result.samplerGroupsMask=1;result.maxBindingsPerGroup=32;result.maxTextureDimension=4096;return result;
    }

    Core::RuntimeResult WaitIdle() override {
        if(health_==GraphicsRHI::DeviceHealth::Failed)return GraphicsFailure("Graphics.WaitIdle","Native ownership is ambiguous; retain storage.");
        if(health_==GraphicsRHI::DeviceHealth::Lost){
            if(uploads_)uploads_->DeviceFailed();
            resources_.Usage().ConfirmDeviceLostForTeardown();AbandonLostFrame();DrainRetired();return Core::RuntimeResult::Success();
        }
        if(currentCommand_){DiscardFrame(activeFrame_);if(health_==GraphicsRHI::DeviceHealth::Failed)return GraphicsFailure("Graphics.WaitIdle","Discard cleanup failed.");}
        const auto waited=NativeWaitIdle(queue_,swapChain_);
        if(waited.status==NativeGpuStatus::DeviceLost){
            if(uploads_)uploads_->DeviceFailed();
            health_=GraphicsRHI::DeviceHealth::Lost;resources_.Usage().ConfirmDeviceLostForTeardown();AbandonLostFrame();
        }else if(!waited){return NativeFailure("Graphics.WaitIdle",waited);}
        else if(auto observed=resources_.Usage().ObserveCompletion(resources_.Usage().LastSubmittedSerial());!observed)return observed;
        if(uploads_)uploads_->ObserveIdle();DrainRetired();
        return Core::RuntimeResult::Success();
    }

    void Shutdown() noexcept override {
        if (!renderer_) {
            binding_.ResetAfterDependentResourcesAreGone();
            return;
        }
        if(auto waited=WaitIdle();!waited)std::terminate();
        if(health_==GraphicsRHI::DeviceHealth::Lost)resources_.Usage().ConfirmDeviceLostForTeardown();
        else resources_.Usage().ConfirmIdleForTeardown();
        if(uploads_){uploads_->ShutdownAfterIdle();uploads_.reset();}
        DrainRetired();
        commandList_.SetBindingRegistry(nullptr);bindings_.reset();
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
        DestroyPresentSemaphores();
        if (initialized_) {
#if JETENGINE_ENABLE_AUTOMATION
            exitScreenshotCapturer();
#endif
            exitRootSignature(renderer_);
            exitResourceLoaderInterface(renderer_);
        }
        for(auto& semaphore:imageAcquired_)if(semaphore){exitSemaphore(renderer_,semaphore);semaphore=nullptr;}
        gpuTelemetry_.Shutdown(renderer_);
        if(ringInitialized_){exitGpuCmdRing(renderer_,&commandRing_);ringInitialized_=false;}
        if (queue_) { exitQueue(renderer_, queue_); queue_ = nullptr; }
        exitRenderer(renderer_); renderer_ = nullptr;
        epochClosed_=true;
        exitGPUConfiguration();
        resources_.Clear(); initialized_ = false; surface_ = {};
        if(health_==GraphicsRHI::DeviceHealth::Ready)health_=GraphicsRHI::DeviceHealth::Unknown;
        binding_.ResetAfterDependentResourcesAreGone();
    }

    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc& surface) override {
        if (auto bound = binding_.PrepareSurfaceLoad(); !bound) { return bound; }
        if(health_!=GraphicsRHI::DeviceHealth::Ready)return GraphicsFailure("LoadRenderSurface","Device epoch is closed.");
        if(surface.generation>UINT32_MAX)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::CapacityExceeded,"LoadRenderSurface");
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
#if defined(ANDROID)
        // Host settings can lag the native window after orientation/session
        // recreation. Request its current drawable size, not a stale rectangle.
        const auto nativeWidth=ANativeWindow_getWidth(handle.window);
        const auto nativeHeight=ANativeWindow_getHeight(handle.window);
        if(nativeWidth>0&&nativeHeight>0){desc.mWidth=static_cast<std::uint32_t>(nativeWidth);desc.mHeight=static_cast<std::uint32_t>(nativeHeight);}
#endif
        desc.mImageCount = getRecommendedSwapchainImageCount(renderer_, &handle);
        desc.mColorFormat = getSupportedSwapchainFormat(renderer_, &desc, COLOR_SPACE_SDR_SRGB);
        desc.mColorSpace = COLOR_SPACE_SDR_SRGB;
        desc.mEnableVsync = false;
        addSwapChain(renderer_, &desc, &swapChain_);
        if (!swapChain_) { return GraphicsFailure("LoadRenderSurface", "The Forge could not create the swapchain."); }
        surface.colorFormat = FromNativeFormat(swapChain_->ppRenderTargets[0]->mFormat);
        // WSI may choose an extent different from the requested host rectangle
        // (notably Android virtual-display/rotation transitions). Projection,
        // viewport and depth must use the actual acquired image dimensions.
        surface.width=swapChain_->ppRenderTargets[0]->mWidth;
        surface.height=swapChain_->ppRenderTargets[0]->mHeight;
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
        for(std::uint32_t image=0;image<surface.imageCount;++image)initSemaphore(renderer_,&presentReady_[image]);
        return Core::RuntimeResult::Success();
    }

    void UnloadRenderSurface(std::uint64_t generation) noexcept override {
        if (!binding_.ValidateOwnerThread("ForgeSurface.Unload")) { return; }
        if (!swapChain_ || generation != surface_.generation) { return; }
        if(auto waited=WaitIdle();!waited)return;
        // Before the swapchain, under the same queue-idle wait: the depth
        // target dies with the generation that created it, so no generation's
        // resources outlive it.
        DestroySurfaceDepthTarget(generation);
        DestroyPresentSemaphores();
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
        if(desc.usage==GraphicsRHI::BufferUsage::Index){return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.CreateBuffer");}
        if(desc.usage!=GraphicsRHI::BufferUsage::Vertex && desc.usage!=GraphicsRHI::BufferUsage::Uniform){return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Graphics.CreateBuffer");}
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
        load.mDesc.mFlags=BUFFER_CREATION_FLAG_OWN_MEMORY_BIT;
        load.mDesc.mSize = desc.byteSize;
        load.pData = initialData;
        load.ppBuffer = &native;
        GpuUseId use;if(auto admitted=ReserveBuffer(load.mDesc,1,use);!admitted)return admitted;
        addResource(&load, nullptr);
        waitForAllResourceLoads();
        if (!native) { (void)resources_.Usage().CancelReservation(use);return GraphicsFailure("Graphics.CreateBuffer", "The Forge vertex-buffer upload failed."); }
        const auto created = resources_.AddBuffer(native,use);
        if(!created.IsValid()){removeResource(native);(void)resources_.Usage().CancelReservation(use);return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::CapacityExceeded,"Graphics.CreateBuffer");}
        resources_.SetBufferDescription(created,desc);outBuffer=created;
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult UpdateBuffer(GraphicsRHI::BufferHandle buffer, const void* data,
                                     std::size_t byteSize) override {
        if(!currentCommand_||commandEnded_)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidTransition,"Graphics.UpdateBuffer");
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
        if(uploads_)uploads_->CancelResource({buffer.DeviceEpoch(),buffer.Index(),buffer.Generation()});
        (void)resources_.Invalidate(buffer);DrainRetired();
    }

    Core::RuntimeResult UploadBuffer(const GraphicsRHI::BufferDesc& desc,const void* data,std::size_t size,GraphicsRHI::BufferHandle& output,GraphicsRHI::UploadTicket& ticket)override{
        if(!uploads_||health_!=GraphicsRHI::DeviceHealth::Ready)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidTransition,"Graphics.UploadBuffer");
        return uploads_->CreateBuffer(desc,data,size,output,ticket);
    }
    Core::RuntimeResult CreateTexture2D(const GraphicsRHI::Texture2DDesc& desc,const GraphicsRHI::TextureMipData* mips,std::size_t count,GraphicsRHI::TextureHandle& output,GraphicsRHI::UploadTicket& ticket)override{
        if(!uploads_||health_!=GraphicsRHI::DeviceHealth::Ready)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidTransition,"Graphics.CreateTexture");
        return uploads_->CreateTexture(desc,mips,count,output,ticket);
    }
    Core::RuntimeResult PollUpload(GraphicsRHI::UploadTicket ticket,GraphicsRHI::UploadStatus& output)override{return uploads_?uploads_->Poll(ticket,output):GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidTransition,"Graphics.PollUpload");}
    Core::RuntimeResult CancelUpload(GraphicsRHI::UploadTicket ticket)override{return uploads_?uploads_->Cancel(ticket):GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidTransition,"Graphics.CancelUpload");}
    Core::RuntimeResult ReleaseUpload(GraphicsRHI::UploadTicket ticket)override{return uploads_?uploads_->Release(ticket):GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidTransition,"Graphics.ReleaseUpload");}
    void DestroyTexture(GraphicsRHI::TextureHandle texture)noexcept override{
        if(uploads_)uploads_->CancelResource({texture.DeviceEpoch(),texture.Index(),texture.Generation()});
        (void)resources_.Invalidate(texture);DrainRetired();
    }
    Core::RuntimeResult CreateBindingLayout(const GraphicsRHI::BindingLayoutDesc& desc,GraphicsRHI::BindingLayoutHandle& output)override{return bindings_&&health_==GraphicsRHI::DeviceHealth::Ready?bindings_->CreateLayout(desc,output):GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidTransition,"Graphics.CreateLayout");}
    Core::RuntimeResult CreateBindingSet(const GraphicsRHI::BindingSetDesc& desc,GraphicsRHI::BindingSetHandle& output)override{return bindings_&&health_==GraphicsRHI::DeviceHealth::Ready?bindings_->CreateSet(desc,output):GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidTransition,"Graphics.CreateSet");}
    Core::RuntimeResult CreateSampler(const GraphicsRHI::SamplerDesc& desc,GraphicsRHI::SamplerHandle& output)override{return bindings_&&health_==GraphicsRHI::DeviceHealth::Ready?bindings_->CreateSampler(desc,output):GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidTransition,"Graphics.CreateSampler");}
    void DestroySampler(GraphicsRHI::SamplerHandle handle)noexcept override{(void)resources_.Invalidate(handle);DrainRetired();}
    void DestroyBindingLayout(GraphicsRHI::BindingLayoutHandle handle)noexcept override{(void)resources_.Invalidate(handle);DrainRetired();}
    void DestroyBindingSet(GraphicsRHI::BindingSetHandle handle)noexcept override{(void)resources_.Invalidate(handle);DrainRetired();}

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
        ::BufferDesc nativeDesc{};nativeDesc.mDescriptors=DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        nativeDesc.mMemoryUsage=RESOURCE_MEMORY_USAGE_CPU_TO_GPU;
        nativeDesc.mFlags=static_cast<BufferCreationFlags>(BUFFER_CREATION_FLAG_PERSISTENT_MAP_BIT|BUFFER_CREATION_FLAG_OWN_MEMORY_BIT);
        nativeDesc.mSize=desc.byteSize;GpuUseId use;
        if(auto admitted=ReserveBuffer(nativeDesc,kFramesInFlight,use);!admitted)return admitted;
        bool allCreated = true;
        for (std::uint32_t frame = 0; frame < kFramesInFlight; ++frame) {
            BufferLoadDesc load = {};
            load.mDesc=nativeDesc;
            load.pData = initialData;
            load.ppBuffer = &frames[frame];
            addResource(&load, nullptr);
            if (!frames[frame]) { allCreated = false; }
        }
        waitForAllResourceLoads();
        if (!allCreated) {
            (void)resources_.Usage().CancelReservation(use);
            for (Buffer* created : frames) {
                if (created) { removeResource(created); }
            }
            return GraphicsFailure("Graphics.CreateBuffer",
                                   "The Forge uniform-buffer allocation failed.");
        }
        const auto created=resources_.AddUniformBuffer(frames,nullptr,desc.byteSize,use);
        if(!created.IsValid()){for(auto* native:frames)removeResource(native);(void)resources_.Usage().CancelReservation(use);return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::CapacityExceeded,"Graphics.CreateBuffer");}
        resources_.SetBufferDescription(created,desc);outBuffer=created;
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc& desc,
                                               GraphicsRHI::PipelineHandle& outPipeline) override {
        if(!desc.bindingLayout.IsValid())return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Graphics.CreatePipeline");
        NativeBindingLayout* declared=nullptr;
        if(desc.bindingLayout.IsValid()){
            declared=resources_.Resolve(desc.bindingLayout);if(!declared)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Graphics.CreatePipeline");
            const GraphicsRHI::BindingLayoutDesc shader{desc.shaderLayoutKey,desc.shaderLayoutVersion,desc.shaderBindings,desc.shaderBindingCount};
            if(auto compatible=GraphicsRHI::ValidateShaderLayoutCompatibility(declared->Description(),shader);!compatible)return compatible;
        }else if(desc.shaderLayoutVersion||desc.shaderLayoutKey||desc.shaderBindings||desc.shaderBindingCount)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Graphics.CreatePipeline");
        if(desc.colorFormat==GraphicsRHI::GraphicsFormat::R8G8B8A8Srgb){return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.CreatePipeline");}
        for(std::uint32_t index=0;index<desc.vertexAttributeCount && index<desc.vertexAttributes.size();++index){
            if(declared&&desc.vertexAttributes[index].semantic==GraphicsRHI::VertexSemantic::Unspecified)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Graphics.CreatePipeline");
        }
        if (!desc.IsValid() || !swapChain_) { return GraphicsFailure("Graphics.CreatePipeline", "A valid descriptor and loaded surface are required."); }
        if(desc.topology!=GraphicsRHI::PrimitiveTopology::TriangleList)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.CreatePipeline");
        for(std::uint32_t index=0;index<desc.vertexAttributeCount;++index){
            const auto& attribute=desc.vertexAttributes[index];const auto format=ToNativeFormat(attribute.format);
            if(format==TinyImageFormat_UNDEFINED||attribute.semantic>GraphicsRHI::VertexSemantic::TexCoord0||attribute.location>=GraphicsRHI::MaxVertexAttributes)
                return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Graphics.CreatePipeline");
            const std::uint32_t bytes=attribute.format==GraphicsRHI::GraphicsFormat::R32G32B32A32Float?16:
                attribute.format==GraphicsRHI::GraphicsFormat::R32G32B32Float?12:attribute.format==GraphicsRHI::GraphicsFormat::R32G32Float?8:4;
            if(!bytes||attribute.offset>desc.vertexStride||bytes>desc.vertexStride-attribute.offset)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Graphics.CreatePipeline");
            for(std::uint32_t previous=0;previous<index;++previous)if(desc.vertexAttributes[previous].location==attribute.location)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::InvalidArgument,"Graphics.CreatePipeline");
        }
        GpuUseId use;if(auto admitted=resources_.Reserve(0,use);!admitted)return admitted;
        Shader* shader = nullptr;
        ShaderLoadDesc shaderDesc = {};
        shaderDesc.mVert.pFileName = desc.vertexShader.c_str();
        shaderDesc.mFrag.pFileName = desc.fragmentShader.c_str();
        addShader(renderer_, &shaderDesc, &shader);
        if (!shader) { (void)resources_.Usage().CancelReservation(use);return GraphicsFailure("Graphics.CreatePipeline", "The Forge could not load the requested shaders."); }

        VertexLayout layout = {};
        layout.mBindingCount = 1;
        layout.mBindings[0].mStride = desc.vertexStride;
        layout.mAttribCount = desc.vertexAttributeCount;
        for (std::uint32_t index = 0; index < desc.vertexAttributeCount; ++index) {
            const auto semantic=desc.vertexAttributes[index].semantic;
            layout.mAttribs[index].mSemantic=semantic==GraphicsRHI::VertexSemantic::Position?SEMANTIC_POSITION:
                semantic==GraphicsRHI::VertexSemantic::Normal?SEMANTIC_NORMAL:
                semantic==GraphicsRHI::VertexSemantic::TexCoord0?SEMANTIC_TEXCOORD0:
                SEMANTIC_COLOR;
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
#if defined(VULKAN)
        const DescriptorSetLayoutDesc* declaredLayouts[4]={};
        if(declared){for(std::uint32_t group=0;group<4;++group)declaredLayouts[group]=&declared->layouts[group];pipelineDesc.pLayouts=declaredLayouts;pipelineDesc.mLayoutCount=4;}
#endif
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
        if (!pipeline) { removeShader(renderer_, shader);(void)resources_.Usage().CancelReservation(use);return GraphicsFailure("Graphics.CreatePipeline", "The Forge could not create the requested graphics pipeline."); }
        const auto created = resources_.AddPipeline(pipeline, shader,use,declared?declared->use:GpuUseId{});
        if(!created.IsValid()){removePipeline(renderer_,pipeline);removeShader(renderer_,shader);(void)resources_.Usage().CancelReservation(use);return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::CapacityExceeded,"Graphics.CreatePipeline");}
        resources_.SetPipelineStride(created,desc.vertexStride);outPipeline=created;
        return Core::RuntimeResult::Success();
    }

    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle pipeline) noexcept override {
        (void)resources_.Invalidate(pipeline);DrainRetired();
    }

    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t frameNumber,GraphicsRHI::FrameContext& outFrame) override {
        outFrame.Invalidate();
        if(currentCommand_)return {GraphicsRHI::FrameAcquireStatus::Failed,GraphicsFailure("Graphics.AcquireFrame","A recording lease is already open.")};
        if(health_!=GraphicsRHI::DeviceHealth::Ready)return {GraphicsRHI::FrameAcquireStatus::Failed,GraphicsFailure("Graphics.AcquireFrame","Device epoch is closed.")};
        if(!swapChain_||!surface_.IsUsable())return {GraphicsRHI::FrameAcquireStatus::Skipped,Core::RuntimeResult::Success()};
        const std::uint64_t requiredSerials=uploads_&&uploads_->HasUnsubmitted()?2:1;
        if(leaseSerial_==UINT64_MAX||resources_.Usage().LastSubmittedSerial()>UINT64_MAX-requiredSerials)
            return {GraphicsRHI::FrameAcquireStatus::Failed,GraphicsRHI::ContentFailure(Core::RuntimeResultCode::CapacityExceeded,"Graphics.AcquireFrame")};
        if(auto polled=PollCompletions();!polled)return {GraphicsRHI::FrameAcquireStatus::Failed,polled};
        currentRingElement_=getNextGpuCmdRingElement(&commandRing_,true,1);
        frameInFlightIndex_=commandRing_.mPoolIndex;
        // The slot fence is confirmed BEFORE reusing its acquire semaphore or
        // CPU-written uniform instance. Submission fences do not certify WSI
        // consumption of present semaphores, so those belong to swapchain images.
        const auto waited=NativeFence(renderer_,currentRingElement_.pFence,true);
        if(!waited)return {GraphicsRHI::FrameAcquireStatus::Failed,NativeFailure("Graphics.AcquireFence",waited)};
        gpuTelemetry_.Completed(renderer_,frameInFlightIndex_);
        if(fenceSerials_[frameInFlightIndex_]){
            if(auto observed=resources_.Usage().ObserveCompletion(fenceSerials_[frameInFlightIndex_]);!observed)return {GraphicsRHI::FrameAcquireStatus::Failed,observed};
        }
        DrainRetired();
        const auto acquired=NativeAcquire(renderer_,swapChain_,imageAcquired_[frameInFlightIndex_],imageIndex_);
        if(acquired.status==NativeGpuStatus::Pending)return {GraphicsRHI::FrameAcquireStatus::Skipped,Core::RuntimeResult::Success()};
        if(acquired.status==NativeGpuStatus::OutOfDate){RequestSurfaceReload();return {GraphicsRHI::FrameAcquireStatus::Skipped,Core::RuntimeResult::Success()};}
        if(!acquired||imageIndex_>=surface_.imageCount)return {GraphicsRHI::FrameAcquireStatus::Failed,NativeFailure("Graphics.AcquireImage",acquired)};
        if(uploads_){
            if(auto uploaded=uploads_->PumpForFrame();!uploaded)return {GraphicsRHI::FrameAcquireStatus::Failed,NativeFailure("Graphics.UploadFrame",uploads_->LastFailure())};
        }
        resetCmdPool(renderer_,currentRingElement_.pCmdPool);currentCommand_=currentRingElement_.pCmds[0];beginCmd(currentCommand_);commandEnded_=false;
        gpuTelemetry_.Begin(currentCommand_,frameInFlightIndex_);
        currentTarget_=swapChain_->ppRenderTargets[imageIndex_];
        RenderTargetBarrier barrier={currentTarget_,RESOURCE_STATE_PRESENT,RESOURCE_STATE_RENDER_TARGET};
        cmdResourceBarrier(currentCommand_,0,nullptr,0,nullptr,1,&barrier);
        const auto target=GraphicsRHI::RenderTargetHandle{imageIndex_,static_cast<std::uint32_t>(surface_.generation),resources_.Epoch()};
        const auto trackedDepth=depthTargets_.Handle();
        const auto depth=GraphicsRHI::RenderTargetHandle{trackedDepth.Index(),trackedDepth.Generation(),resources_.Epoch()};
        commandList_.Begin(currentCommand_,currentTarget_,target,depthTargets_.Target(),depth,surface_.width,surface_.height,frameInFlightIndex_);
        activeFrame_={surface_.generation,frameNumber,&commandList_,target,depth,resources_.Epoch(),++leaseSerial_};
        if(auto recording=resources_.Usage().BeginRecording(!uploads_);!recording){DiscardFrame(activeFrame_);return {GraphicsRHI::FrameAcquireStatus::Failed,recording};}
        outFrame=activeFrame_;return {GraphicsRHI::FrameAcquireStatus::Ready,Core::RuntimeResult::Success()};
    }

    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext& frame) override {
        if(!Matches(frame))return GraphicsFailure("Graphics.SubmitFrame","Frame lease is invalid, stale or foreign.");
        if(!commandList_.ValidationResult()){
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
            if(probeGate_){(void)NativeGateSignal(*probeGate_);probeGate_=nullptr;}
#endif
            auto invalid=commandList_.ValidationResult();DiscardFrame(frame);return invalid;
        }
        cmdBindRenderTargets(currentCommand_,nullptr);
        RenderTargetBarrier barrier={currentTarget_,RESOURCE_STATE_RENDER_TARGET,RESOURCE_STATE_PRESENT};
        cmdResourceBarrier(currentCommand_,0,nullptr,0,nullptr,1,&barrier);gpuTelemetry_.End(currentCommand_,frameInFlightIndex_);endCmd(currentCommand_);commandEnded_=true;
        const auto submitted=NativeSubmit(queue_,currentCommand_,currentRingElement_.pFence,imageAcquired_[frameInFlightIndex_],presentReady_[imageIndex_]);
        if(!submitted){frame.Invalidate();return NativeFailure("Graphics.SubmitFrame",submitted);}
        std::uint64_t serial=0;
        if(auto confirmed=resources_.Usage().SubmitConfirmed(serial);!confirmed){health_=GraphicsRHI::DeviceHealth::Failed;frame.Invalidate();return confirmed;}
        fenceSerials_[frameInFlightIndex_]=serial;gpuTelemetry_.Submitted(frameInFlightIndex_);
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
        if(probeGate_){
            probePending_=NativeFence(renderer_,currentRingElement_.pFence,false).status==NativeGpuStatus::Pending;
            probeRetained_=resources_.Usage().Stats().retiringBytes>probeRetiringBaseline_;
            const auto released=NativeGateSignal(*probeGate_);probeGate_=nullptr;
            if(!released){frame.Invalidate();return NativeFailure("Graphics.ProbeSignal",released);}
        }
#endif
        const auto presented=NativePresent(queue_,swapChain_,imageIndex_,presentReady_[imageIndex_]);
        EndLease();frame.Invalidate();
        if(presented.status==NativeGpuStatus::OutOfDate){RequestSurfaceReload();return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::GraphicsFailure,"Graphics.PresentOutOfDate");}
        return presented?Core::RuntimeResult::Success():NativeFailure("Graphics.Present",presented);
    }

    void DiscardFrame(GraphicsRHI::FrameContext& frame) noexcept override {
        if(!Matches(frame)){frame.Invalidate();return;}
        if(health_!=GraphicsRHI::DeviceHealth::Ready){frame.Invalidate();return;}
        gpuTelemetry_.Discard(frameInFlightIndex_);
        // These commands have never been submitted. Drop their references,
        // replace the recording with a cleanup command and resolve the REAL
        // acquire wait/present obligation. Its confirmed submission is a real
        // cleanup serial, never a successful application frame or upload.
        if(!commandEnded_){cmdBindRenderTargets(currentCommand_,nullptr);endCmd(currentCommand_);}
        commandList_.End();resources_.Usage().DiscardRecording();
        resetCmdPool(renderer_,currentRingElement_.pCmdPool);beginCmd(currentCommand_);
#if defined(VULKAN)
        RenderTargetBarrier barrier={currentTarget_,RESOURCE_STATE_UNDEFINED,RESOURCE_STATE_PRESENT};
        cmdResourceBarrier(currentCommand_,0,nullptr,0,nullptr,1,&barrier);
#endif
        // D3D12 PRESENT and COMMON are the same state; an empty command list
        // leaves the unsubmitted application's image in PRESENT already.
        endCmd(currentCommand_);commandEnded_=true;
        if(auto recording=resources_.Usage().BeginRecording(false);!recording){health_=GraphicsRHI::DeviceHealth::Failed;frame.Invalidate();return;}
        const auto submitted=NativeSubmit(queue_,currentCommand_,currentRingElement_.pFence,imageAcquired_[frameInFlightIndex_],presentReady_[imageIndex_]);
        if(!submitted){(void)NativeFailure("Graphics.DiscardSubmit",submitted);frame.Invalidate();return;}
        std::uint64_t serial=0;
        if(!resources_.Usage().SubmitConfirmed(serial)){health_=GraphicsRHI::DeviceHealth::Failed;frame.Invalidate();return;}
        fenceSerials_[frameInFlightIndex_]=serial;
        const auto presented=NativePresent(queue_,swapChain_,imageIndex_,presentReady_[imageIndex_]);
        EndLease();frame.Invalidate();DrainRetired();
        if(presented.status==NativeGpuStatus::OutOfDate)RequestSurfaceReload();
        else if(!presented)(void)NativeFailure("Graphics.DiscardPresent",presented);
    }

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
    Core::RuntimeResult ValidateRetirement(ForgeLifetimeProbeResult& output){
        if(!swapChain_||currentCommand_)return GraphicsFailure("Graphics.LifetimeProbe","A loaded idle recording boundary is required.");
        if(auto idle=WaitIdle();!idle)return idle;
        const auto baseline=resources_.Usage().Stats();
        const std::uint32_t bytes[16]={};GraphicsRHI::BufferDesc desc{sizeof(bytes),sizeof(std::uint32_t)};
        GraphicsRHI::BufferHandle buffer;
        auto result=CreateBuffer(desc,bytes,sizeof(bytes),buffer);if(!result)return result;
        const auto allocation=resources_.Usage().Stats().allocatedBytes-baseline.allocatedBytes;
        GraphicsRHI::FrameContext frame;auto acquired=AcquireFrame(UINT64_MAX-1,frame);
        if(!acquired.IsReady()){DestroyBuffer(buffer);return acquired.result?GraphicsFailure("Graphics.LifetimeProbe","Native acquire skipped."):acquired.result;}
        frame.commandList->BindVertexBuffer(buffer,desc.stride);DestroyBuffer(buffer);
        const bool recordedRetained=!resources_.Resolve(buffer)&&resources_.Usage().Stats().allocatedBytes>baseline.allocatedBytes;
        DiscardFrame(frame);
        if(auto idle=WaitIdle();!idle)return idle;
        const bool discarded=recordedRetained&&!frame.IsValid()&&resources_.Usage().Stats().allocatedBytes==baseline.allocatedBytes;
        if(!discarded)return GraphicsFailure("Graphics.LifetimeProbe","Recorded/discarded allocation lifetime mismatch.");

        result=CreateBuffer(desc,bytes,sizeof(bytes),buffer);if(!result)return result;
        acquired=AcquireFrame(UINT64_MAX-2,frame);
        if(!acquired.IsReady()){DestroyBuffer(buffer);return acquired.result?GraphicsFailure("Graphics.LifetimeProbe","Second native acquire skipped."):acquired.result;}
        NativeGpuTestGate gate;
        // Every return path signals the native wait before waiting for the
        // queue and releasing the event/fence. Never leave a test GPU gate open.
        struct GateGuard final {NativeGpuTestGate& gate;Queue* queue;SwapChain* surface;std::thread watchdog;
            ~GateGuard(){const auto signaled=NativeGateSignal(gate);if(watchdog.joinable())watchdog.join();const auto idle=NativeWaitIdle(queue,surface);
                if((!signaled&&signaled.status!=NativeGpuStatus::DeviceLost)||(!idle&&idle.status!=NativeGpuStatus::DeviceLost))std::terminate();
                NativeGateDestroy(gate);}
        } guard{gate,queue_,swapChain_,{}};
        const auto created=NativeGateCreate(renderer_,queue_,currentCommand_,gate);
        if(!created){DestroyBuffer(buffer);DiscardFrame(frame);return GraphicsFailure("Graphics.LifetimeProbe","Native gate creation failed.");}
        // Bound the test's GPU wait even if a native submit unexpectedly blocks
        // its calling thread. A watchdog-triggered completion cannot satisfy
        // the pending-fence witness, so it fails the test rather than faking it.
        guard.watchdog=std::thread([&gate]{std::this_thread::sleep_for(std::chrono::milliseconds(100));(void)NativeGateSignal(gate);});
        frame.commandList->BindVertexBuffer(buffer,desc.stride);
        frame.commandList->ClearRenderTarget(frame.renderTarget,{0.025F,0.045F,0.09F,1.0F});
        probeRetiringBaseline_=baseline.retiringBytes;DestroyBuffer(buffer);probePending_=probeRetained_=false;probeGate_=&gate;
        result=SubmitFrame(frame);probeGate_=nullptr;
        if(!result)return result;
        const auto submitted=resources_.Usage().LastSubmittedSerial();
        if(auto idle=WaitIdle();!idle)return idle;
        const bool reclaimed=resources_.Usage().Stats().allocatedBytes==baseline.allocatedBytes;
        if(!probePending_||!probeRetained_||!reclaimed)return GraphicsFailure("Graphics.LifetimeProbe","Actual pending-fence retention/reclamation failed.");
        output={resources_.Epoch(),allocation,submitted,resources_.Usage().CompletedSerial(),probePending_,probeRetained_,discarded};
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult ValidateUploads(ForgeUploadProbeResult& output){
        if(auto idle=WaitIdle();!idle)return idle;
        const auto baseline=resources_.Usage().Stats().allocatedBytes;
        const auto bytes=CurrentGpuLimits().uploadBytesPerFrame+1024*1024;
        UploadMemoryBlock source;if(!source.Allocate(UploadMemoryBlock::Reservation(bytes)))return GraphicsFailure("Graphics.UploadProbe","Input allocation failed.");
        std::memset(source.Data(),0x5a,static_cast<std::size_t>(bytes));
        GraphicsRHI::BufferHandle buffer;GraphicsRHI::TextureHandle texture;GraphicsRHI::UploadTicket bufferTicket,textureTicket;
        struct Cleanup final{ForgeGraphicsDevice& device;GraphicsRHI::BufferHandle& buffer;GraphicsRHI::TextureHandle& texture;GraphicsRHI::UploadTicket& a;GraphicsRHI::UploadTicket& b;
            ~Cleanup(){if(a.IsValid()){(void)device.CancelUpload(a);(void)device.ReleaseUpload(a);}if(b.IsValid()){(void)device.CancelUpload(b);(void)device.ReleaseUpload(b);}device.DestroyBuffer(buffer);device.DestroyTexture(texture);}
        } cleanup{*this,buffer,texture,bufferTicket,textureTicket};
        auto result=UploadBuffer({static_cast<std::size_t>(bytes),4},source.Data(),static_cast<std::size_t>(bytes),buffer,bufferTicket);if(!result)return result;
        const std::uint8_t pixels[24]={255,0,0,255,0,255,0,255,0,0,255,255,255,255,0,255,0,255,255,255,255,0,255,255};
        GraphicsRHI::TextureMipData mip{pixels,sizeof(pixels),8};result=CreateTexture2D({2,3,1,GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm},&mip,1,texture,textureTicket);if(!result)return result;
        GraphicsRHI::UploadStatus a,b;result=PollUpload(bufferTicket,a);if(!result)return result;result=PollUpload(textureTicket,b);if(!result)return result;
        if(a.state!=GraphicsRHI::UploadState::Pending||b.state!=GraphicsRHI::UploadState::Pending)return GraphicsFailure("Graphics.UploadProbe","CPU creation fabricated residency.");
        std::uint64_t peak=0;bool partial=false;
        for(std::uint32_t frameIndex=0;frameIndex<2;++frameIndex){
            GraphicsRHI::FrameContext frame;auto acquired=AcquireFrame(UINT64_MAX-100-frameIndex,frame);
            if(!acquired.IsReady())return GraphicsFailure("Graphics.UploadProbe","Upload frame acquire failed.");
            peak=std::max(peak,resources_.Usage().Stats().uploadBytesThisFrame);
            frame.commandList->ClearRenderTarget(frame.renderTarget,{0.025F,0.045F,0.09F,1.0F});
            result=SubmitFrame(frame);if(!result)return result;
            result=WaitIdle();if(!result)return result;
            if(!PollUpload(bufferTicket,a)||!PollUpload(textureTicket,b))return GraphicsFailure("Graphics.UploadProbe","Ticket resolution failed.");
            if(!frameIndex)partial=a.state==GraphicsRHI::UploadState::Pending;
        }
        const bool resident=a.state==GraphicsRHI::UploadState::Completed&&b.state==GraphicsRHI::UploadState::Completed&&resources_.Usage().IsResident({buffer.DeviceEpoch(),buffer.Index(),buffer.Generation()});
        if(!partial||!resident||peak>CurrentGpuLimits().uploadBytesPerFrame||uploads_->Stats().copyBytes)return GraphicsFailure("Graphics.UploadProbe","Split upload/fence/copy reservation invariant failed.");
        (void)ReleaseUpload(bufferTicket);bufferTicket={};(void)ReleaseUpload(textureTicket);textureTicket={};DestroyBuffer(buffer);buffer={};DestroyTexture(texture);texture={};
        if(resources_.Usage().Stats().allocatedBytes!=baseline)return GraphicsFailure("Graphics.UploadProbe","Native upload allocation did not reclaim.");
        output={resources_.Epoch(),bytes,peak,CurrentGpuLimits().uploadBytesPerFrame,2,partial,resident};return Core::RuntimeResult::Success();
    }
#endif

#if JETENGINE_ENABLE_AUTOMATION
    bool RequestScreenshot(const std::string& name) {
        if (!initialized_ || name.empty()) { return false; }
        requestScreenshotCapture(name.c_str());
        return true;
    }
#endif

private:
    Core::RuntimeResult ReserveBuffer(const ::BufferDesc& desc,std::uint32_t copies,GpuUseId& output){
        if(!renderer_||health_!=GraphicsRHI::DeviceHealth::Ready)return GraphicsFailure("Graphics.Allocation","A healthy initialized epoch is required.");
        const auto limits=CurrentGpuLimits();
        if(!desc.mSize||desc.mSize>limits.allocationBytes||!copies)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::CapacityExceeded,"Graphics.Allocation");
        ResourceSizeAlign allocation{};getBufferSizeAlign(renderer_,&desc,&allocation);
        if(!allocation.mSize||allocation.mSize<desc.mSize||allocation.mSize>limits.allocationBytes/copies)
            return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::CapacityExceeded,"Graphics.Allocation");
        return resources_.Reserve(allocation.mSize*copies,output);
    }
    Core::RuntimeResult NativeFailure(const char* stage,NativeGpuResult failure){
        health_=failure.status==NativeGpuStatus::DeviceLost?GraphicsRHI::DeviceHealth::Lost:GraphicsRHI::DeviceHealth::Failed;
        resources_.Usage().SubmissionFailed();
        if(uploads_)uploads_->DeviceFailed();
        char message[128]={};(void)std::snprintf(message,sizeof(message),"Native operation failed; status=%u;code=%lld. Ownership retained.",static_cast<unsigned>(failure.status),static_cast<long long>(failure.code));
        return GraphicsFailure(stage,message);
    }
    Core::RuntimeResult PollCompletions(){
        if(uploads_){const auto uploaded=uploads_->PollCompletions();if(!uploaded)return NativeFailure("Graphics.UploadFence",uploaded);}
        for(std::uint32_t slot=0;slot<kFramesInFlight;++slot){
            if(!fenceSerials_[slot]||fenceSerials_[slot]<=resources_.Usage().CompletedSerial())continue;
            const auto status=NativeFence(renderer_,commandRing_.pFences[slot][0],false);
            if(status.status==NativeGpuStatus::Pending)continue;
            if(!status)return NativeFailure("Graphics.PollFence",status);
            if(auto observed=resources_.Usage().ObserveCompletion(fenceSerials_[slot]);!observed)return observed;
        }
        if(uploads_)uploads_->ObserveIdle();DrainRetired();return Core::RuntimeResult::Success();
    }
    bool Matches(const GraphicsRHI::FrameContext& frame) const noexcept {
        return currentCommand_&&frame.IsValid()&&frame.commandList==&commandList_&&frame.deviceEpoch==resources_.Epoch()&&
            frame.surfaceGeneration==surface_.generation&&frame.leaseSerial==activeFrame_.leaseSerial&&frame.frameNumber==activeFrame_.frameNumber;
    }
    void EndLease() noexcept {commandList_.End();currentCommand_=nullptr;currentTarget_=nullptr;commandEnded_=false;activeFrame_.Invalidate();}
    void AbandonLostFrame() noexcept {EndLease();}
    static void RequestSurfaceReload(){ReloadDesc reload{};reload.mType=RELOAD_TYPE_RENDERTARGET;requestReload(&reload);}
    void DestroyPresentSemaphores() noexcept {
        for(auto& semaphore:presentReady_)if(semaphore){exitSemaphore(renderer_,semaphore);semaphore=nullptr;}
    }
    void DrainRetired() noexcept {
        bool progress=false;
        do{
            progress=false;ForgeResourceRegistry::RemovedBuffer buffer;
            while(resources_.TakeRetiredBuffer(buffer)){
                progress=true;if(buffer.descriptorSet)removeDescriptorSet(renderer_,buffer.descriptorSet);
                for(std::uint32_t i=0;i<buffer.frameCount;++i)if(buffer.frames[i])removeResource(buffer.frames[i]);
            }
            ForgeResourceRegistry::RemovedPipeline pipeline;
            while(resources_.TakeRetiredPipeline(pipeline)){
                progress=true;if(pipeline.pipeline)removePipeline(renderer_,pipeline.pipeline);if(pipeline.shader)removeShader(renderer_,pipeline.shader);
                if(pipeline.layout.IsValid())(void)resources_.Usage().ReleaseNativeOwner(pipeline.layout);
            }
            ForgeResourceRegistry::RemovedOpaque opaque;
            while(resources_.TakeRetiredOpaque(opaque)){
                progress=true;
                if(opaque.kind==NativeOpaqueKind::Texture)removeResource(static_cast<Texture*>(opaque.value));
                else if(opaque.kind==NativeOpaqueKind::Sampler)removeSampler(renderer_,static_cast<Sampler*>(opaque.value));
                else if(opaque.kind==NativeOpaqueKind::Layout&&bindings_)bindings_->Release(static_cast<NativeBindingLayout*>(opaque.value));
                else if(opaque.kind==NativeOpaqueKind::BindingSet&&bindings_)bindings_->Release(static_cast<NativeBindingSet*>(opaque.value));
                else std::terminate();
            }
        }while(progress);
    }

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
    std::array<Semaphore*,kFramesInFlight> imageAcquired_{};
    std::array<Semaphore*,256> presentReady_{};
    GpuTimestampTelemetry gpuTelemetry_;
    std::array<std::uint64_t,kFramesInFlight> fenceSerials_{};
    SwapChain* swapChain_ = nullptr;
    ForgeSurfaceDepthTargets depthTargets_;
    Cmd* currentCommand_ = nullptr;
    RenderTarget* currentTarget_ = nullptr;
    std::uint32_t imageIndex_ = 0;
    std::uint32_t frameInFlightIndex_ = 0;
    std::uint64_t leaseSerial_=0;
    GraphicsRHI::FrameContext activeFrame_{};
    GraphicsRHI::RenderSurfaceDesc surface_{};
    ForgeResourceRegistry resources_;
    ForgeCommandList commandList_;
    std::unique_ptr<ForgeUploadService> uploads_;
    std::unique_ptr<ForgeBindingRegistry> bindings_;
    bool initialized_ = false;
    bool ringInitialized_=false,commandEnded_=false,epochClosed_=false;
    GraphicsRHI::DeviceHealth health_=GraphicsRHI::DeviceHealth::Unknown;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
    NativeGpuTestGate* probeGate_=nullptr;
    std::uint64_t probeRetiringBaseline_=0;
    bool probePending_=false,probeRetained_=false;
#endif
};

} // namespace JetEngine::ForgeBackend::Private

namespace JetEngine::ForgeBackend {

std::unique_ptr<GraphicsRHI::IGraphicsDevice> CreateForgeGraphicsDevice(std::uint64_t deviceEpoch) {
    return std::make_unique<Private::ForgeGraphicsDevice>(deviceEpoch);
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

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
Core::RuntimeResult ValidateForgeResourceLifetime(GraphicsRHI::IGraphicsDevice& device,ForgeLifetimeProbeResult& output){
    auto* forge=dynamic_cast<Private::ForgeGraphicsDevice*>(&device);
    return forge?forge->ValidateRetirement(output):GraphicsRHI::ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.LifetimeProbe");
}
Core::RuntimeResult ValidateForgeUploads(GraphicsRHI::IGraphicsDevice& device,ForgeUploadProbeResult& output){
    auto* forge=dynamic_cast<Private::ForgeGraphicsDevice*>(&device);
    return forge?forge->ValidateUploads(output):GraphicsRHI::ContentFailure(Core::RuntimeResultCode::Unsupported,"Graphics.UploadProbe");
}
#endif

#if JETENGINE_ENABLE_AUTOMATION
bool RequestForgeScreenshot(GraphicsRHI::IGraphicsDevice& device, const std::string& captureName) {
    auto* forge = dynamic_cast<Private::ForgeGraphicsDevice*>(&device);
    return forge && forge->RequestScreenshot(captureName);
}
#endif

} // namespace JetEngine::ForgeBackend
