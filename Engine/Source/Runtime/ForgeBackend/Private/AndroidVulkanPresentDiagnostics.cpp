#include "AndroidVulkanPresentDiagnostics.h"

#if defined(ANDROID) && defined(JETENGINE_DEBUG)

#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include "Common_3/Graphics/ThirdParty/OpenSource/volk/volk.h"
#include "Common_3/OS/ThirdParty/OpenSource/agdk/include/swappy/swappyVk.h"

#include <android/log.h>
#include <sys/system_properties.h>

#include <atomic>
#include <cinttypes>
#include <cstdint>
#include <cstring>
#include <limits>

namespace JetEngine::ForgeBackend::Private {
namespace {

constexpr const char* kLogTag = "JetEngineVulkan";
constexpr const char* kPresentModeProperty = "debug.jetengine.present_mode";
std::atomic<std::uint64_t> gSwappyPresentSequence{0};
std::atomic<std::uint64_t> gRawPresentSequence{0};
PFN_vkQueuePresentKHR gRealRawQueuePresent = nullptr;
PFN_vkGetDeviceQueue gRealGetDeviceQueue = nullptr;

const char* ResultName(VkResult result) noexcept {
    switch (result) {
    case VK_SUCCESS: return "VK_SUCCESS";
    case VK_NOT_READY: return "VK_NOT_READY";
    case VK_TIMEOUT: return "VK_TIMEOUT";
    case VK_EVENT_SET: return "VK_EVENT_SET";
    case VK_EVENT_RESET: return "VK_EVENT_RESET";
    case VK_INCOMPLETE: return "VK_INCOMPLETE";
    case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
    case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
    case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
    case VK_ERROR_DEVICE_LOST: return "VK_ERROR_DEVICE_LOST";
    case VK_ERROR_MEMORY_MAP_FAILED: return "VK_ERROR_MEMORY_MAP_FAILED";
    case VK_ERROR_LAYER_NOT_PRESENT: return "VK_ERROR_LAYER_NOT_PRESENT";
    case VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
    case VK_ERROR_FEATURE_NOT_PRESENT: return "VK_ERROR_FEATURE_NOT_PRESENT";
    case VK_ERROR_INCOMPATIBLE_DRIVER: return "VK_ERROR_INCOMPATIBLE_DRIVER";
    case VK_ERROR_TOO_MANY_OBJECTS: return "VK_ERROR_TOO_MANY_OBJECTS";
    case VK_ERROR_FORMAT_NOT_SUPPORTED: return "VK_ERROR_FORMAT_NOT_SUPPORTED";
    case VK_ERROR_FRAGMENTED_POOL: return "VK_ERROR_FRAGMENTED_POOL";
    case VK_ERROR_SURFACE_LOST_KHR: return "VK_ERROR_SURFACE_LOST_KHR";
    case VK_ERROR_NATIVE_WINDOW_IN_USE_KHR: return "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR";
    case VK_SUBOPTIMAL_KHR: return "VK_SUBOPTIMAL_KHR";
    case VK_ERROR_OUT_OF_DATE_KHR: return "VK_ERROR_OUT_OF_DATE_KHR";
    case VK_ERROR_INCOMPATIBLE_DISPLAY_KHR: return "VK_ERROR_INCOMPATIBLE_DISPLAY_KHR";
    case VK_ERROR_VALIDATION_FAILED_EXT: return "VK_ERROR_VALIDATION_FAILED_EXT";
    default: return "VK_RESULT_UNRECOGNIZED";
    }
}

bool IsExpectedPresentResult(VkResult result) noexcept {
    return result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR ||
           result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_ERROR_DEVICE_LOST;
}

void LogBefore(const char* path, std::uint64_t sequence, VkQueue queue,
               const VkPresentInfoKHR* presentInfo) noexcept {
    if (sequence > 3) { return; }
    const std::uint32_t imageIndex =
        presentInfo && presentInfo->pImageIndices && presentInfo->swapchainCount > 0
            ? presentInfo->pImageIndices[0]
            : std::numeric_limits<std::uint32_t>::max();
    __android_log_print(
        ANDROID_LOG_INFO, kLogTag,
        "JetEngineVulkanPresent {\"schema\":1,\"phase\":\"before\","
        "\"path\":\"%s\",\"sequence\":%" PRIu64 ",\"queue\":\"%p\","
        "\"waitSemaphoreCount\":%u,"
        "\"swapchainCount\":%u,\"imageIndex\":%u}",
        path, sequence, static_cast<void*>(queue),
        presentInfo ? presentInfo->waitSemaphoreCount : 0,
        presentInfo ? presentInfo->swapchainCount : 0, imageIndex);
}

void LogAfter(const char* path, std::uint64_t sequence, VkQueue queue,
              const VkPresentInfoKHR* presentInfo, VkResult result) noexcept {
    if (sequence > 3 && IsExpectedPresentResult(result)) { return; }
    const std::uint32_t imageIndex =
        presentInfo && presentInfo->pImageIndices && presentInfo->swapchainCount > 0
            ? presentInfo->pImageIndices[0]
            : std::numeric_limits<std::uint32_t>::max();
    __android_log_print(
        IsExpectedPresentResult(result) ? ANDROID_LOG_INFO : ANDROID_LOG_ERROR, kLogTag,
        "JetEngineVulkanPresent {\"schema\":1,\"phase\":\"after\","
        "\"path\":\"%s\",\"sequence\":%" PRIu64 ",\"queue\":\"%p\","
        "\"result\":%d,"
        "\"resultName\":\"%s\",\"waitSemaphoreCount\":%u,"
        "\"swapchainCount\":%u,\"imageIndex\":%u}",
        path, sequence, static_cast<void*>(queue), static_cast<int>(result), ResultName(result),
        presentInfo ? presentInfo->waitSemaphoreCount : 0,
        presentInfo ? presentInfo->swapchainCount : 0, imageIndex);
}

VKAPI_ATTR VkResult VKAPI_CALL LoggedRawQueuePresent(
    VkQueue queue, const VkPresentInfoKHR* presentInfo) {
    const std::uint64_t sequence =
        gRawPresentSequence.fetch_add(1, std::memory_order_relaxed) + 1;
    LogBefore("raw", sequence, queue, presentInfo);
    const VkResult result = gRealRawQueuePresent
                                ? gRealRawQueuePresent(queue, presentInfo)
                                : VK_ERROR_INITIALIZATION_FAILED;
    LogAfter("raw", sequence, queue, presentInfo, result);
    return result;
}

VKAPI_ATTR void VKAPI_CALL LoggedGetDeviceQueue(
    VkDevice device, std::uint32_t queueFamilyIndex, std::uint32_t queueIndex,
    VkQueue* queue) {
    if (gRealGetDeviceQueue) {
        gRealGetDeviceQueue(device, queueFamilyIndex, queueIndex, queue);
    } else if (queue) {
        *queue = VK_NULL_HANDLE;
    }
    __android_log_print(
        ANDROID_LOG_INFO, kLogTag,
        "JetEngineVulkanPresent {\"schema\":1,\"phase\":\"queue.get\","
        "\"device\":\"%p\",\"queueFamilyIndex\":%u,\"queueIndex\":%u,"
        "\"queue\":\"%p\"}",
        static_cast<void*>(device), queueFamilyIndex, queueIndex,
        queue ? static_cast<void*>(*queue) : nullptr);
}

} // namespace

extern "C" bool gSwappyEnabled;

void ConfigureAndroidVulkanPresentDiagnostics() noexcept {
    static bool configured = false;
    if (configured) { return; }
    configured = true;

    gRealRawQueuePresent = ::vkQueuePresentKHR;
    if (gRealRawQueuePresent) { ::vkQueuePresentKHR = &LoggedRawQueuePresent; }
    gRealGetDeviceQueue = ::vkGetDeviceQueue;
    if (gRealGetDeviceQueue) { ::vkGetDeviceQueue = &LoggedGetDeviceQueue; }

    char requestedMode[PROP_VALUE_MAX] = {};
    const int propertyLength = __system_property_get(kPresentModeProperty, requestedMode);
    const bool useRawPresent = propertyLength > 0 && std::strcmp(requestedMode, "raw") == 0;
    if (useRawPresent) { gSwappyEnabled = false; }

    __android_log_print(
        ANDROID_LOG_INFO, kLogTag,
        "JetEngineVulkanPresent {\"schema\":1,\"phase\":\"configure\","
        "\"mode\":\"%s\",\"rawHookInstalled\":%s,\"queueHookInstalled\":%s,"
        "\"swappyEnabled\":%s}",
        useRawPresent ? "raw" : "swappy", gRealRawQueuePresent ? "true" : "false",
        gRealGetDeviceQueue ? "true" : "false",
        gSwappyEnabled ? "true" : "false");
}

extern "C" VkResult __real_SwappyVk_queuePresent(
    VkQueue queue,
    const VkPresentInfoKHR* presentInfo);

extern "C" VkResult __wrap_SwappyVk_queuePresent(
    VkQueue queue,
    const VkPresentInfoKHR* presentInfo) {
    const std::uint64_t sequence =
        gSwappyPresentSequence.fetch_add(1, std::memory_order_relaxed) + 1;
    LogBefore("swappy", sequence, queue, presentInfo);
    const VkResult result = __real_SwappyVk_queuePresent(queue, presentInfo);
    LogAfter("swappy", sequence, queue, presentInfo, result);
    return result;
}

extern "C" void __real_SwappyVk_setQueueFamilyIndex(
    VkDevice device,
    VkQueue queue,
    std::uint32_t queueFamilyIndex);

extern "C" void __wrap_SwappyVk_setQueueFamilyIndex(
    VkDevice device,
    VkQueue queue,
    std::uint32_t queueFamilyIndex) {
    __android_log_print(
        ANDROID_LOG_INFO, kLogTag,
        "JetEngineVulkanPresent {\"schema\":1,\"phase\":\"queue.register\","
        "\"device\":\"%p\",\"queue\":\"%p\",\"queueFamilyIndex\":%u}",
        static_cast<void*>(device), static_cast<void*>(queue), queueFamilyIndex);
    __real_SwappyVk_setQueueFamilyIndex(device, queue, queueFamilyIndex);
}

} // namespace JetEngine::ForgeBackend::Private

#endif
