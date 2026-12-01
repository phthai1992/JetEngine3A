#include "PayloadPages.h"
#include <cstddef>
#if defined(ANDROID)
#include <sys/mman.h>
#include <unistd.h>
#else
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif
namespace JetEngine::Asset::Private {
std::uint64_t PayloadPages::Reservation(std::uint64_t bytes) noexcept {
    if (!bytes || bytes > SIZE_MAX)
        return 0;
#if defined(ANDROID)
    const auto queried = sysconf(_SC_PAGESIZE);
    if (queried <= 0)
        return 0;
    const auto alignment = static_cast<std::uint64_t>(queried);
#else
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    const auto alignment = static_cast<std::uint64_t>(info.dwAllocationGranularity);
#endif
    if (!alignment || bytes > UINT64_MAX - (alignment - 1))
        return 0;
    const auto size = ((bytes + alignment - 1) / alignment) * alignment;
    return size <= SIZE_MAX ? size : 0;
}
bool PayloadPages::Allocate(std::uint64_t bytes) noexcept {
    if (data_ || !bytes || Reservation(bytes) != bytes)
        return false;
#if defined(ANDROID)
    data_ = mmap(nullptr, static_cast<std::size_t>(bytes), PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (data_ == MAP_FAILED) {
        data_ = nullptr;
        return false;
    }
#else
    data_ =
        VirtualAlloc(nullptr, static_cast<SIZE_T>(bytes), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!data_)
        return false;
#endif
    bytes_ = bytes;
    return true;
}
void PayloadPages::Reset() noexcept {
    if (!data_)
        return;
#if defined(ANDROID)
    (void)munmap(data_, static_cast<std::size_t>(bytes_));
#else
    (void)VirtualFree(data_, 0, MEM_RELEASE);
#endif
    data_ = nullptr;
    bytes_ = 0;
}
}
