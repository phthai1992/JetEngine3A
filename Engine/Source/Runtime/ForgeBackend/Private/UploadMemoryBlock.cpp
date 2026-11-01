#include "UploadMemoryBlock.h"
#if defined(ANDROID)
#include <sys/mman.h>
#include <unistd.h>
#else
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif
namespace JetEngine::ForgeBackend::Private {
std::uint64_t UploadMemoryBlock::Reservation(std::uint64_t bytes) noexcept {
    if(!bytes||bytes>SIZE_MAX)return 0;
#if defined(ANDROID)
    const auto queried=sysconf(_SC_PAGESIZE);if(queried<=0)return 0;
    const auto alignment=static_cast<std::uint64_t>(queried);
#else
    SYSTEM_INFO system{};GetSystemInfo(&system);const auto alignment=static_cast<std::uint64_t>(system.dwAllocationGranularity);
#endif
    if(!alignment||bytes>UINT64_MAX-(alignment-1))return 0;
    const auto result=((bytes+alignment-1)/alignment)*alignment;return result<=SIZE_MAX?result:0;
}
bool UploadMemoryBlock::Allocate(std::uint64_t reserved) noexcept {
    if(data_||!reserved||Reservation(reserved)!=reserved)return false;
#if defined(ANDROID)
    data_=mmap(nullptr,static_cast<std::size_t>(reserved),PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if(data_==MAP_FAILED){data_=nullptr;return false;}
#else
    data_=VirtualAlloc(nullptr,static_cast<SIZE_T>(reserved),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!data_)return false;
#endif
    bytes_=reserved;return true;
}
void UploadMemoryBlock::Reset() noexcept {
    if(!data_)return;
#if defined(ANDROID)
    (void)munmap(data_,static_cast<std::size_t>(bytes_));
#else
    (void)VirtualFree(data_,0,MEM_RELEASE);
#endif
    data_=nullptr;bytes_=0;
}
}
