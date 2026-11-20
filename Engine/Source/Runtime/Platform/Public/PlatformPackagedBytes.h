#pragma once

#include "RuntimeResult.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace JetEngine::Platform {

struct PlatformByteView final {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
};

struct PlatformByteSourceLimits final {
    std::uint32_t maxRequests = 128;
    std::uint32_t maxChunkBytes = 1024 * 1024;
    std::uint64_t maxReservedChunkBytes = 8ULL * 1024 * 1024;
    std::uint64_t maxCpuAllocationBytes = 256ULL * 1024 * 1024;
};

struct PlatformByteSourceStats final {
    std::uint32_t outstanding = 0;
    std::uint32_t peakOutstanding = 0;
    std::uint64_t reservedBytes = 0;
    std::uint64_t peakReservedBytes = 0;
    std::uint64_t metadataBytes = 0;
};

struct PlatformByteReadDesc final {
    // Borrowed during BeginRead; the worker copies the validated portable path.
    const char* relativePath = nullptr;
    std::uint64_t offset = 0;
    std::uint32_t byteCount = 0;
    std::uint64_t sessionGeneration = 0;
};

enum class PlatformByteReadState : std::uint8_t {
    Pending,
    Ready,
    Failed,
    Cancelled,
};

class PlatformByteReadWorker;

class PlatformByteReadTicket final {
public:
    [[nodiscard]] bool IsValid() const noexcept {
        return owner_ != nullptr && value_ != 0 && generation_ != 0;
    }
    [[nodiscard]] std::uint64_t Value() const noexcept { return value_; }
    [[nodiscard]] std::uint64_t Generation() const noexcept { return generation_; }

private:
    friend class PlatformByteReadWorker;
    const PlatformByteReadWorker* owner_ = nullptr;
    std::uint64_t value_ = 0;
    std::uint64_t generation_ = 0;
};

struct PlatformByteReadCompletion final {
    PlatformByteReadState state = PlatformByteReadState::Pending;
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    // Source-owned, immutable, 64-byte aligned storage valid until terminal Release.
    PlatformByteView bytes{};
};

/// Request-local read-only range reader executed on the worker thread.
using PlatformRangeReader = Core::RuntimeResult (*)(void* context,
                                                    const char* relativePath,
                                                    std::uint64_t offset,
                                                    std::uint8_t* destination,
                                                    std::size_t count,
                                                    const std::atomic_bool& cancelled);

/// Validates a portable relative packaged path:
/// non-empty, <= 512 bytes, '/' separators only, no empty/'.'/'..' segments,
/// ASCII [A-Za-z0-9._-/] only (rejects drive prefixes, UNC paths, backslashes).
[[nodiscard]] bool IsPortablePackagedPath(const char* path) noexcept;

/// Single bounded background worker thread for read-only packaged byte-range IO.
/// BeginRead/Poll/Cancel/Release/Stats/StopAndJoin/Restart run on the owner thread.
class PlatformByteReadWorker final {
public:
    PlatformByteReadWorker(PlatformByteSourceLimits limits,
                           PlatformRangeReader reader,
                           void* context = nullptr,
                           void (*contextDeleter)(void*) = nullptr);
    ~PlatformByteReadWorker();

    PlatformByteReadWorker(const PlatformByteReadWorker&) = delete;
    PlatformByteReadWorker& operator=(const PlatformByteReadWorker&) = delete;

    [[nodiscard]] Core::RuntimeResult BeginRead(const PlatformByteReadDesc& desc,
                                                PlatformByteReadTicket& output);
    [[nodiscard]] Core::RuntimeResult Poll(PlatformByteReadTicket ticket,
                                           PlatformByteReadCompletion& output);
    [[nodiscard]] Core::RuntimeResult Cancel(PlatformByteReadTicket ticket);
    [[nodiscard]] Core::RuntimeResult Release(PlatformByteReadTicket ticket);
    [[nodiscard]] PlatformByteSourceStats Stats() const;
    void StopAndJoin();
    [[nodiscard]] Core::RuntimeResult Restart();

private:
    [[nodiscard]] PlatformByteReadTicket MakeTicket(std::uint64_t value,
                                                    std::uint64_t generation) const noexcept {
        PlatformByteReadTicket ticket{};
        ticket.owner_ = this;
        ticket.value_ = value;
        ticket.generation_ = generation;
        return ticket;
    }

    [[nodiscard]] bool Owns(PlatformByteReadTicket ticket) const noexcept {
        return ticket.owner_ == this;
    }

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/// Creates the OS-native read-only packaged byte source anchored under Cooked/.
[[nodiscard]] Core::Owned<PlatformByteReadWorker> CreatePlatformPackagedByteSource(
    PlatformByteSourceLimits limits = {},
    const char* rootDirectory = nullptr,
    void* platformContext = nullptr);

} // namespace JetEngine::Platform
