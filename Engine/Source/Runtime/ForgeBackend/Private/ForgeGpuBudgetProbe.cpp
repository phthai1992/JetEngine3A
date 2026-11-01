// Test-only native capability probe. Catalog role DeviceProbe excludes it from
// shipping linkage and the common CPU suite inventory. All native types stay here.
#include "Common_3/Graphics/ThirdParty/OpenSource/VulkanSDK/include/vulkan/vulkan.h"
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {
int Fail(const char* stage){std::printf("{\"status\":\"Failed\",\"stage\":\"%s\"}\n",stage);return 1;}
}
int RunForgeGpuBudgetProbe(){
    VkInstance instance=VK_NULL_HANDLE;VkDevice device=VK_NULL_HANDLE;
    VkBuffer buffer=VK_NULL_HANDLE;VkDeviceMemory memory=VK_NULL_HANDLE;
    VkApplicationInfo app{};app.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO;app.pApplicationName="JetEngineBudgetProbe";app.apiVersion=VK_API_VERSION_1_1;
    VkInstanceCreateInfo create{};create.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;create.pApplicationInfo=&app;
    if(vkCreateInstance(&create,nullptr,&instance)!=VK_SUCCESS){return Fail("Instance");}
    std::uint32_t count=0;vkEnumeratePhysicalDevices(instance,&count,nullptr);
    std::vector<VkPhysicalDevice> devices(count);
    if(!count || vkEnumeratePhysicalDevices(instance,&count,devices.data())!=VK_SUCCESS){vkDestroyInstance(instance,nullptr);return Fail("PhysicalDevice");}
    const auto physical=devices[0];VkPhysicalDeviceProperties properties{};vkGetPhysicalDeviceProperties(physical,&properties);
    VkPhysicalDeviceMemoryProperties memoryProperties{};vkGetPhysicalDeviceMemoryProperties(physical,&memoryProperties);
    std::uint32_t familyCount=0;vkGetPhysicalDeviceQueueFamilyProperties(physical,&familyCount,nullptr);
    std::vector<VkQueueFamilyProperties> families(familyCount);vkGetPhysicalDeviceQueueFamilyProperties(physical,&familyCount,families.data());
    std::uint32_t family=familyCount;
    for(std::uint32_t index=0;index<familyCount;++index){if(families[index].queueCount && (families[index].queueFlags&VK_QUEUE_GRAPHICS_BIT)){family=index;break;}}
    if(family==familyCount){vkDestroyInstance(instance,nullptr);return Fail("GraphicsQueue");}
    float priority=1.0f;VkDeviceQueueCreateInfo queue{};queue.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;queue.queueFamilyIndex=family;queue.queueCount=1;queue.pQueuePriorities=&priority;
    VkDeviceCreateInfo deviceCreate{};deviceCreate.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;deviceCreate.queueCreateInfoCount=1;deviceCreate.pQueueCreateInfos=&queue;
    if(vkCreateDevice(physical,&deviceCreate,nullptr,&device)!=VK_SUCCESS){vkDestroyInstance(instance,nullptr);return Fail("Device");}
    constexpr VkDeviceSize requested=128ULL*1024*1024;
    VkBufferCreateInfo bufferCreate{};bufferCreate.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;bufferCreate.size=requested;
    bufferCreate.usage=VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;bufferCreate.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
    bool success=vkCreateBuffer(device,&bufferCreate,nullptr,&buffer)==VK_SUCCESS;
    VkMemoryRequirements requirements{};if(success){vkGetBufferMemoryRequirements(device,buffer,&requirements);}
    std::uint32_t type=memoryProperties.memoryTypeCount;
    for(std::uint32_t index=0;success && index<memoryProperties.memoryTypeCount;++index){
        if((requirements.memoryTypeBits&(1U<<index)) && (memoryProperties.memoryTypes[index].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)){type=index;break;}
    }
    success=success && type<memoryProperties.memoryTypeCount;
    VkDeviceSize heapBytes=0;
    if(success){
        heapBytes=memoryProperties.memoryHeaps[memoryProperties.memoryTypes[type].heapIndex].size;
        VkMemoryAllocateInfo allocate{};allocate.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;allocate.allocationSize=requirements.size;allocate.memoryTypeIndex=type;
        success=vkAllocateMemory(device,&allocate,nullptr,&memory)==VK_SUCCESS;
    }
    if(success){success=vkBindBufferMemory(device,buffer,memory,0)==VK_SUCCESS;}
    // No command was recorded/submitted: releasing this probe has no fence use.
    if(buffer){vkDestroyBuffer(device,buffer,nullptr);}if(memory){vkFreeMemory(device,memory,nullptr);}
    vkDestroyDevice(device,nullptr);vkDestroyInstance(instance,nullptr);
    if(!success){return Fail("PoolReservation");}
    std::printf("{\"status\":\"Passed\",\"apiVersion\":%u,\"vendorId\":%u,\"deviceId\":%u,\"requestedBytes\":%llu,\"reservedBytes\":%llu,\"heapBytes\":%llu,\"submissions\":0}\n",
        properties.apiVersion,properties.vendorID,properties.deviceID,static_cast<unsigned long long>(requested),
        static_cast<unsigned long long>(requirements.size),static_cast<unsigned long long>(heapBytes));
    return 0;
}
