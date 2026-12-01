#pragma once
#include "CookedPayload.h"

namespace JetEngine::Asset {
class IAssetByteSource;
class ByteReadTicket final {
public:
    [[nodiscard]] bool IsValid() const noexcept {
        return owner_ && value_ != 0 && generation_ != 0;
    }
    [[nodiscard]] std::uint64_t Value() const noexcept {
        return value_;
    }
    [[nodiscard]] std::uint64_t Generation() const noexcept {
        return generation_;
    }

private:
    friend class IAssetByteSource;
    const IAssetByteSource* owner_ = nullptr;
    std::uint64_t value_ = 0, generation_ = 0;
};
struct ByteReadDesc final {
    // Borrowed during BeginRead; the source copies the validated portable path.
    const char* relativePath = nullptr;
    std::uint64_t offset = 0;
    std::uint32_t byteCount = 0;
    std::uint64_t sessionGeneration = 0;
};
enum class ByteReadState { Pending, Ready, Failed, Cancelled };
struct ByteReadCompletion final {
    ByteReadState state = ByteReadState::Pending;
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    ByteView bytes; // source-owned, immutable and valid until terminal Release
};
// Injected into the owning service, never into gameplay or an IO worker caller.
// Owner-thread methods; worker implementations keep all native streams private.
class IAssetByteSource {
public:
    virtual ~IAssetByteSource() = default;
    [[nodiscard]] virtual Core::RuntimeResult BeginRead(const ByteReadDesc&,
                                                        ByteReadTicket& output) = 0;
    [[nodiscard]] virtual Core::RuntimeResult Poll(ByteReadTicket, ByteReadCompletion& output) = 0;
    [[nodiscard]] virtual Core::RuntimeResult Cancel(ByteReadTicket) = 0;
    // Pending work cannot release its reservation before worker acknowledgement.
    [[nodiscard]] virtual Core::RuntimeResult Release(ByteReadTicket) = 0;

protected:
    ByteReadTicket MakeTicket(std::uint64_t value, std::uint64_t generation) const noexcept {
        ByteReadTicket ticket;
        ticket.owner_ = this;
        ticket.value_ = value;
        ticket.generation_ = generation;
        return ticket;
    }
    bool Owns(ByteReadTicket ticket) const noexcept {
        return ticket.owner_ == this;
    }
};
} // namespace JetEngine::Asset
