#pragma once
#include <cstdint>
#include <utility>
namespace JetEngine::Asset::Private {
class PayloadPages final {
public:
    PayloadPages() = default;
    ~PayloadPages() {
        Reset();
    }
    PayloadPages(const PayloadPages&) = delete;
    PayloadPages& operator=(const PayloadPages&) = delete;
    PayloadPages(PayloadPages&& other) noexcept
        : data_(std::exchange(other.data_, nullptr)), bytes_(std::exchange(other.bytes_, 0)) {
    }
    PayloadPages& operator=(PayloadPages&& other) noexcept {
        if (this != &other) {
            Reset();
            data_ = std::exchange(other.data_, nullptr);
            bytes_ = std::exchange(other.bytes_, 0);
        }
        return *this;
    }
    static std::uint64_t Reservation(std::uint64_t) noexcept;
    bool Allocate(std::uint64_t) noexcept;
    void Reset() noexcept;
    std::uint8_t* Data() noexcept {
        return static_cast<std::uint8_t*>(data_);
    }
    const std::uint8_t* Data() const noexcept {
        return static_cast<const std::uint8_t*>(data_);
    }
    std::uint64_t Bytes() const noexcept {
        return bytes_;
    }

private:
    void* data_ = nullptr;
    std::uint64_t bytes_ = 0;
};
}
