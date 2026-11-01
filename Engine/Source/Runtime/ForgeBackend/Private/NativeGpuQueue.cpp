#include "BuildConfig.h"
#include "NativeGpuQueue.h"
#include "Common_3/Utilities/Interfaces/IThread.h"
#if JETENGINE_ENABLE_AUTOMATION
#include "Common_3/Application/Interfaces/IScreenshot.h"
#endif
#include <limits>

namespace JetEngine::ForgeBackend::Private {
namespace {
#if defined(VULKAN)
NativeGpuResult Result(VkResult code) noexcept {
    if(code==VK_SUCCESS||code==VK_SUBOPTIMAL_KHR)return {NativeGpuStatus::Success,code};
    if(code==VK_NOT_READY||code==VK_TIMEOUT)return {NativeGpuStatus::Pending,code};
    if(code==VK_ERROR_OUT_OF_DATE_KHR)return {NativeGpuStatus::OutOfDate,code};
    return {code==VK_ERROR_DEVICE_LOST?NativeGpuStatus::DeviceLost:NativeGpuStatus::Failure,code};
}
struct QueueLock final {Mutex* value;explicit QueueLock(Queue* queue):value(queue->mVk.pSubmitMutex){acquireMutex(value);}~QueueLock(){releaseMutex(value);}};
#else
NativeGpuResult Result(HRESULT code) noexcept {
    if(SUCCEEDED(code))return {NativeGpuStatus::Success,code};
    const bool lost=code==DXGI_ERROR_DEVICE_REMOVED||code==DXGI_ERROR_DEVICE_RESET||code==DXGI_ERROR_DEVICE_HUNG||code==DXGI_ERROR_DRIVER_INTERNAL_ERROR;
    return {lost?NativeGpuStatus::DeviceLost:NativeGpuStatus::Failure,code};
}
NativeGpuResult FenceResult(Fence* fence,bool wait) noexcept {
    if(!fence->mDx.mFenceValue)return {NativeGpuStatus::Success,0};
    for(unsigned attempt=0;attempt<51;++attempt){
        const auto completed=fence->mDx.pFence->GetCompletedValue();
        if(completed==UINT64_MAX)return {NativeGpuStatus::DeviceLost,DXGI_ERROR_DEVICE_REMOVED};
        if(completed>=fence->mDx.mFenceValue)return {NativeGpuStatus::Success,0};
        if(!wait)return {NativeGpuStatus::Pending,0};
        const auto event=fence->mDx.pFence->SetEventOnCompletion(fence->mDx.mFenceValue,fence->mDx.pWaitIdleFenceEvent);
        if(FAILED(event))return Result(event);
        const auto waited=WaitForSingleObject(fence->mDx.pWaitIdleFenceEvent,100);
        if(waited!=WAIT_OBJECT_0 && waited!=WAIT_TIMEOUT)return {NativeGpuStatus::Failure,GetLastError()};
    }
    return {NativeGpuStatus::Failure,WAIT_TIMEOUT}; // retain ownership on an unconfirmed wait
}
#endif
}
NativeGpuResult NativeAcquire(Renderer* renderer,SwapChain* surface,Semaphore* acquired,std::uint32_t& image) noexcept {
    if(!renderer||!surface||!acquired)return {};
#if defined(VULKAN)
    if(acquired->mVk.mSignaled)return {};
    const auto result=Result(vkAcquireNextImageKHR(renderer->mVk.pDevice,surface->mVk.pSwapChain,1000000000ULL,acquired->mVk.pSemaphore,VK_NULL_HANDLE,&image));
    if(result){acquired->mVk.mSignaled=true;acquired->mVk.mCurrentNodeIndex=0;}
    return result;
#else
    const auto health=Result(renderer->mDx.pDevice->GetDeviceRemovedReason());if(!health)return health;
    image=surface->mDx.pSwapChain->GetCurrentBackBufferIndex();
    return image<surface->mImageCount?NativeGpuResult{NativeGpuStatus::Success,0}:NativeGpuResult{};
#endif
}
NativeGpuResult NativeSubmit(Queue* queue,Cmd* command,Fence* fence,Semaphore* wait,Semaphore* signal) noexcept {
    if(!queue||!command||!fence)return {};
#if defined(VULKAN)
    if(queue->mVk.mGpuMode==GPU_MODE_LINKED || (signal&&signal->mVk.mSignaled) || (wait&&!wait->mVk.mSignaled))return {};
    QueueLock lock(queue);
    auto result=Result(vkGetFenceStatus(queue->mVk.pRenderer->mVk.pDevice,fence->mVk.pFence));if(!result)return result;
    result=Result(vkResetFences(queue->mVk.pRenderer->mVk.pDevice,1,&fence->mVk.pFence));if(!result)return result;
    const VkPipelineStageFlags stage=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    VkSubmitInfo submit{};submit.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount=1;submit.pCommandBuffers=&command->mVk.pCmdBuf;
    submit.waitSemaphoreCount=wait?1:0;submit.pWaitSemaphores=wait?&wait->mVk.pSemaphore:nullptr;submit.pWaitDstStageMask=wait?&stage:nullptr;
    submit.signalSemaphoreCount=signal?1:0;submit.pSignalSemaphores=signal?&signal->mVk.pSemaphore:nullptr;
    result=Result(vkQueueSubmit(queue->mVk.pQueue,1,&submit,fence->mVk.pFence));
    if(result){if(wait)wait->mVk.mSignaled=false;if(signal){signal->mVk.mSignaled=true;signal->mVk.mCurrentNodeIndex=queue->mNodeIndex;}}
    return result;
#else
    if(fence->mDx.mFenceValue>=UINT64_MAX-1||(signal&&signal->mDx.mFenceValue>=UINT64_MAX-1))return {};
    if(wait){const auto waited=Result(queue->mDx.pQueue->Wait(wait->mDx.pFence,wait->mDx.mFenceValue));if(!waited)return waited;}
    ID3D12CommandList* commands[]={command->mDx.pCmdList};queue->mDx.pQueue->ExecuteCommandLists(1,commands);
    if(signal){const auto signaled=Result(queue->mDx.pQueue->Signal(signal->mDx.pFence,signal->mDx.mFenceValue+1));if(!signaled)return signaled;++signal->mDx.mFenceValue;}
    const auto submitted=Result(queue->mDx.pQueue->Signal(fence->mDx.pFence,fence->mDx.mFenceValue+1));if(submitted)++fence->mDx.mFenceValue;
    return submitted;
#endif
}
NativeGpuResult NativeFence(Renderer* renderer,Fence* fence,bool wait) noexcept {
    if(!renderer||!fence)return {};
#if defined(VULKAN)
    return Result(wait?vkWaitForFences(renderer->mVk.pDevice,1,&fence->mVk.pFence,VK_TRUE,5000000000ULL):vkGetFenceStatus(renderer->mVk.pDevice,fence->mVk.pFence));
#else
    const auto health=Result(renderer->mDx.pDevice->GetDeviceRemovedReason());if(!health)return health;
    return FenceResult(fence,wait);
#endif
}
NativeGpuResult NativeWaitIdle(Queue* queue,SwapChain* surface) noexcept {
    if(!queue)return {NativeGpuStatus::Success,0};
#if defined(VULKAN)
    QueueLock lock(queue);auto result=Result(vkQueueWaitIdle(queue->mVk.pQueue));if(!result)return result;
    if(surface&&surface->mVk.pPresentQueue&&surface->mVk.pPresentQueue!=queue->mVk.pQueue)
        result=Result(vkQueueWaitIdle(surface->mVk.pPresentQueue));
    return result;
#else
    (void)surface;auto* fence=queue->mDx.pFence;if(!fence||fence->mDx.mFenceValue>=UINT64_MAX-1)return {};
    const auto signaled=Result(queue->mDx.pQueue->Signal(fence->mDx.pFence,fence->mDx.mFenceValue+1));if(!signaled)return signaled;
    ++fence->mDx.mFenceValue;return FenceResult(fence,true);
#endif
}
NativeGpuResult NativePresent(Queue* queue,SwapChain* surface,std::uint32_t image,Semaphore* ready) noexcept {
    if(!queue||!surface||image>=surface->mImageCount||!ready)return {};
    bool captureConsumed=false;
#if JETENGINE_ENABLE_AUTOMATION
    if(isScreenshotCaptureRequested()){
        ScreenshotDesc capture{};capture.pRenderTarget=surface->ppRenderTargets[image];capture.ppWaitSemaphores=&ready;
        capture.mWaitSemaphoresCount=1;capture.mColorSpace=surface->mColorSpace;capture.discardAlpha=true;capture.flipRedBlue=false;
        captureScreenshot(&capture);
        captureConsumed=true;
    }
#endif
#if defined(VULKAN)
    if(!ready->mVk.mSignaled&&!captureConsumed)return {};
    VkPresentInfoKHR present{};present.sType=VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount=ready->mVk.mSignaled?1:0;present.pWaitSemaphores=ready->mVk.mSignaled?&ready->mVk.pSemaphore:nullptr;
    present.swapchainCount=1;present.pSwapchains=&surface->mVk.pSwapChain;present.pImageIndices=&image;
    QueueLock lock(queue);
    const auto result=Result(vkQueuePresentKHR(surface->mVk.pPresentQueue?surface->mVk.pPresentQueue:queue->mVk.pQueue,&present));
    if(result||result.status==NativeGpuStatus::OutOfDate)ready->mVk.mSignaled=false;
    return result;
#else
    (void)captureConsumed;
    return Result(surface->mDx.pSwapChain->Present(surface->mDx.mSyncInterval,surface->mDx.mFlags));
#endif
}

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
NativeGpuResult NativeGateCreate(Renderer* renderer,Queue* queue,Cmd* command,NativeGpuTestGate& gate) noexcept {
#if defined(VULKAN)
    (void)queue;VkEventCreateInfo desc{};desc.sType=VK_STRUCTURE_TYPE_EVENT_CREATE_INFO;
    const auto created=Result(vkCreateEvent(renderer->mVk.pDevice,&desc,nullptr,&gate.event));if(!created)return created;
    gate.device=renderer->mVk.pDevice;
    vkCmdWaitEvents(command->mVk.pCmdBuf,1,&gate.event,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,nullptr,0,nullptr,0,nullptr);
    return created;
#else
    (void)command;auto created=Result(renderer->mDx.pDevice->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&gate.fence)));
    return created?Result(queue->mDx.pQueue->Wait(gate.fence,1)):created;
#endif
}
NativeGpuResult NativeGateSignal(NativeGpuTestGate& gate) noexcept {
    std::lock_guard<std::mutex> lock(gate.control);
    if(gate.signaled)return {NativeGpuStatus::Success,0};
#if defined(VULKAN)
    const auto result=gate.event?Result(vkSetEvent(gate.device,gate.event)):NativeGpuResult{NativeGpuStatus::Success,0};
#else
    const auto result=gate.fence?Result(gate.fence->Signal(1)):NativeGpuResult{NativeGpuStatus::Success,0};
#endif
    if(result)gate.signaled=true;return result;
}
void NativeGateDestroy(NativeGpuTestGate& gate) noexcept {
#if defined(VULKAN)
    if(gate.event)vkDestroyEvent(gate.device,gate.event,nullptr);
    gate.event=VK_NULL_HANDLE;gate.device=VK_NULL_HANDLE;
#else
    if(gate.fence)gate.fence->Release();
    gate.fence=nullptr;
#endif
    gate.signaled=false;
}
#endif
} // namespace JetEngine::ForgeBackend::Private
