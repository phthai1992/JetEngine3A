#pragma once
#include "BuildConfig.h"
#include "Common_3/Graphics/Interfaces/IGraphics.h"
#include <cstdint>
#include <mutex>

namespace JetEngine::ForgeBackend::Private {
enum class NativeGpuStatus : std::uint8_t { Success,Pending,OutOfDate,DeviceLost,Failure };
struct NativeGpuResult final {
    NativeGpuStatus status=NativeGpuStatus::Failure;
    std::int64_t code=0;
    explicit operator bool() const noexcept{return status==NativeGpuStatus::Success;}
};
// Checked private native operations, because the pinned facade's void submit/
// wait entry points cannot certify ownership transfer or completion. One
// graphics queue, one command buffer and binary acquire/present semaphores.
// The Forge owns all native objects; these functions borrow them for the call.
NativeGpuResult NativeAcquire(Renderer*,SwapChain*,Semaphore*,std::uint32_t&) noexcept;
NativeGpuResult NativeSubmit(Queue*,Cmd*,Fence*,Semaphore* wait,Semaphore* signal) noexcept;
NativeGpuResult NativeFence(Renderer*,Fence*,bool wait) noexcept;
NativeGpuResult NativeWaitIdle(Queue*,SwapChain*) noexcept;
NativeGpuResult NativePresent(Queue*,SwapChain*,std::uint32_t,Semaphore*) noexcept;
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
struct NativeGpuTestGate final {
    std::mutex control;bool signaled=false;
#if defined(VULKAN)
    VkEvent event=VK_NULL_HANDLE;VkDevice device=VK_NULL_HANDLE;
#else
    ID3D12Fence* fence=nullptr;
#endif
};
NativeGpuResult NativeGateCreate(Renderer*,Queue*,Cmd*,NativeGpuTestGate&) noexcept;
NativeGpuResult NativeGateSignal(NativeGpuTestGate&) noexcept;
void NativeGateDestroy(NativeGpuTestGate&) noexcept;
#endif
} // namespace JetEngine::ForgeBackend::Private
