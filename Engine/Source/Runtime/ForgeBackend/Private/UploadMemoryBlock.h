#pragma once
#include <cstddef>
#include <cstdint>
namespace JetEngine::ForgeBackend::Private {
// Private CPU copy storage for asynchronous GPU uploads. Native staging buffers
// receive copies; the GPU never borrows this address. Exact page reservations
// can be admitted before allocation and are charged to the CPU asset allowance.
class UploadMemoryBlock final {
public:
    ~UploadMemoryBlock(){Reset();}
    UploadMemoryBlock()=default;
    UploadMemoryBlock(const UploadMemoryBlock&)=delete;
    UploadMemoryBlock& operator=(const UploadMemoryBlock&)=delete;
    static std::uint64_t Reservation(std::uint64_t bytes) noexcept;
    bool Allocate(std::uint64_t reservedBytes) noexcept;
    void Reset() noexcept;
    std::uint8_t* Data() noexcept{return static_cast<std::uint8_t*>(data_);}
    const std::uint8_t* Data() const noexcept{return static_cast<const std::uint8_t*>(data_);}
    std::uint64_t ReservedBytes() const noexcept{return bytes_;}
private:
    void* data_=nullptr;std::uint64_t bytes_=0;
};
}
