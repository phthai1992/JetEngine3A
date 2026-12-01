// Standalone benchmark: link World.cpp and RenderSceneBuilder.cpp, not the test runner.
#include "World.h"
#include "WorldTestAccess.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>
#include <cstdlib>
#include <new>
#include <cstdint>
#if defined(_WIN32)
#define NOMINMAX
#include <Windows.h>
#include <Psapi.h>
#pragma comment(lib, "Psapi.lib")
#else
#include <sys/resource.h>
#endif

namespace {
struct AllocationHeader {
    void* base;
    std::size_t size;
};
std::size_t allocations = 0, liveBytes = 0, peakBytes = 0;
std::size_t PeakResidentBytes() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS counters{};
    return GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))
               ? counters.PeakWorkingSetSize
               : 0;
#else
    rusage usage{};
    return getrusage(RUSAGE_SELF, &usage) == 0 ? static_cast<std::size_t>(usage.ru_maxrss) * 1024
                                               : 0;
#endif
}
void* Allocate(std::size_t size, std::size_t alignment) {
    alignment = std::max(alignment, alignof(AllocationHeader));
    void* base = std::malloc(size + alignment + sizeof(AllocationHeader));
    if (!base)
        throw std::bad_alloc();
    const auto address =
        (reinterpret_cast<std::uintptr_t>(base) + sizeof(AllocationHeader) + alignment - 1) &
        ~(alignment - 1);
    auto* header = reinterpret_cast<AllocationHeader*>(address) - 1;
    *header = {base, size};
    ++allocations;
    liveBytes += size;
    peakBytes = std::max(peakBytes, liveBytes);
    return reinterpret_cast<void*>(address);
}
void Free(void* value) noexcept {
    if (!value)
        return;
    auto* header = static_cast<AllocationHeader*>(value) - 1;
    liveBytes -= header->size;
    std::free(header->base);
}
}
void* operator new(std::size_t size) {
    return Allocate(size, alignof(std::max_align_t));
}
void* operator new[](std::size_t size) {
    return ::operator new(size);
}
void operator delete(void* value) noexcept {
    Free(value);
}
void operator delete[](void* value) noexcept {
    Free(value);
}
void operator delete(void* value, std::size_t) noexcept {
    Free(value);
}
void operator delete[](void* value, std::size_t) noexcept {
    Free(value);
}
void* operator new(std::size_t size, std::align_val_t alignment) {
    return Allocate(size, static_cast<std::size_t>(alignment));
}
void* operator new[](std::size_t size, std::align_val_t alignment) {
    return ::operator new(size, alignment);
}
void operator delete(void* value, std::align_val_t) noexcept {
    Free(value);
}
void operator delete[](void* value, std::align_val_t) noexcept {
    Free(value);
}
void operator delete(void* value, std::size_t, std::align_val_t) noexcept {
    Free(value);
}
void operator delete[](void* value, std::size_t, std::align_val_t) noexcept {
    Free(value);
}

int main(int argc, char** argv) {
    using namespace JetEngine;
    const unsigned count =
        argc > 1 ? static_cast<unsigned>(std::strtoul(argv[1], nullptr, 10)) : 2048;
    constexpr unsigned samples = 1000;
    if (count < 100 || count > 65536)
        return 8;
    for (const char* mode :
         {"clean", "1%-dirty", "all-dirty", "sparse-high-water", "deep", "mass-release"}) {
        peakBytes = liveBytes;
        World::World world(World::WorldId{1}, 1);
        std::vector<World::EntityId> ids;
        for (unsigned i = 0; i < count; ++i)
            ids.push_back(world.CreateEntity());
        if (mode[0] == 'd')
            for (unsigned i = 1; i < count; ++i) {
                if (!world.SetParent(ids[i], ids[i - 1]))
                    return 1;
            }
        if (mode[0] == 's') {
            for (unsigned i = 1; i < count; ++i)
                if (!world.DestroyEntity(ids[i]))
                    return 2;
            World::WorldTestAccess::FlushPendingRelease(world);
        }
        world.UpdateTransforms();
        std::vector<double> times;
        times.reserve(samples);
        std::size_t timedAllocations = 0;
        for (unsigned sample = 0; sample < samples; ++sample) {
            if (mode[0] == 'm' && sample) {
                ids.clear();
                for (unsigned i = 0; i < count; ++i)
                    ids.push_back(world.CreateEntity());
            }
            const unsigned dirty = mode[0] == 'a'   ? count
                                   : mode[0] == '1' ? count / 100
                                   : mode[0] == 'd' ? 1
                                                    : 0;
            auto local = Math::Transform::Identity();
            local.translation = Math::Vec3(float(sample + 1), 0, 0);
            for (unsigned i = 0; i < dirty; ++i)
                if (!world.SetLocalTransform(ids[i], local))
                    return 3;
            if (mode[0] == 'm')
                for (auto id : ids)
                    if (!world.DestroyEntity(id))
                        return 4;
            const auto beforeAllocations = allocations;
            const auto start = std::chrono::steady_clock::now();
            if (mode[0] == 'm')
                World::WorldTestAccess::FlushPendingRelease(world);
            else
                world.UpdateTransforms();
            timedAllocations += allocations - beforeAllocations;
            times.push_back(
                std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start)
                    .count());
            if (mode[0] == 'm') {
                if (world.AliveEntityCount() != 0)
                    return 5;
                for (auto id : ids)
                    if (world.IsAlive(id))
                        return 9;
            } else {
                const unsigned alive = mode[0] == 's' ? 1 : count;
                for (unsigned index = 0; index < alive; ++index) {
                    auto matrix = Math::Mat4::Identity();
                    if (!world.GetWorldMatrix(ids[index], matrix))
                        return 6;
                    const float expected =
                        (mode[0] == 'd' || index < dirty) ? float(sample + 1) : 0.f;
                    if (std::abs(float(matrix.Col(3).x) - expected) > 0.001f)
                        return 7;
                    if (std::abs(float(matrix.Col(0).x) - 1.f) > 0.001f ||
                        std::abs(float(matrix.Col(1).y) - 1.f) > 0.001f ||
                        std::abs(float(matrix.Col(2).z) - 1.f) > 0.001f)
                        return 10;
                }
            }
        }
        std::sort(times.begin(), times.end());
        std::printf(
            "%s,count=%u,samples=%u,p95_us=%.3f,p99_us=%.3f,oracle=passed,allocations=%zu,live_requested_bytes=%zu,peak_requested_bytes=%zu,process_peak_rss_bytes=%zu\n",
            mode, count, samples, times[949], times[989], timedAllocations, liveBytes, peakBytes,
            PeakResidentBytes());
    }
}
