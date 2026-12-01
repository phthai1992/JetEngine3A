#pragma once
#include "AssetSessionService.h"
#include <array>
#include <atomic>
#include <thread>
#include <utility>
#include <exception>
namespace JetEngine::RenderCore {
class GpuContentStore;
class ContentPinLedger;
// Inert generation-qualified claim. Release explicitly through its service.
struct ContentClaim final {
    std::uint64_t domain = 0;
    std::uint32_t index = UINT32_MAX, generation = 0;
};
struct ContentPinRecord final {
    std::uint64_t domain = 0;
    std::uint32_t index = UINT32_MAX, generation = 0;
    Asset::AssetScope scope{};
    std::uint64_t mask = 0;
    std::array<std::uint32_t, 64> entryGenerations{};
    std::uint64_t submissionObligation = 0;
};
// Move-only recording obligation, borrowing the owning service. Reset and
// destruction are owner-thread operations. The service outlives every pin;
// moving a pin does not move/retain its service or create shared ownership.
class ContentPin final {
    friend class ContentPinLedger;

public:
    ContentPin() = default;
    ~ContentPin() {
        reset();
    }
    ContentPin(const ContentPin&) = delete;
    ContentPin& operator=(const ContentPin&) = delete;
    ContentPin(ContentPin&& p) noexcept {
        *this = std::move(p);
    }
    ContentPin& operator=(ContentPin&& p) noexcept {
        if (this != &p) {
            reset();
            owner_ = std::exchange(p.owner_, nullptr);
            index_ = p.index_;
            generation_ = p.generation_;
        }
        return *this;
    }
    explicit operator bool() const noexcept;
    GpuContentStore* operator->() const noexcept;
    Asset::AssetScope Scope() const noexcept;
    void reset() noexcept;

private:
    ContentPinLedger* owner_ = nullptr;
    std::uint32_t index_ = UINT32_MAX, generation_ = 0;
};
// Fixed service-owned claim/recording/submission ledger. Generations never wrap.
// Retiring entries stay charged until claims, pins and actual fence obligations
// drain. This layer carries no World/Level handles or gameplay/provider pointers.
class ContentPinLedger final {
    friend class ContentPin;
    struct Entry {
        std::uint32_t generation = 1, claims = 0, pins = 0;
        bool active = false, retiring = false;
        std::uint64_t fence = 0;
        GpuContentStore* resource = nullptr;
    };
    struct ClaimSlot {
        std::uint32_t generation = 1, entry = 0, entryGeneration = 0;
        bool active = false;
        Asset::AssetScope scope{};
    };
    struct PinSlot {
        std::uint32_t generation = 1;
        bool active = false;
        Asset::AssetScope scope{};
        std::uint64_t mask = 0;
        std::array<std::uint32_t, 64> entries{};
        std::uint64_t submission = 0;
        GpuContentStore* resource = nullptr;
    };

public:
    ContentPinLedger() : domain_(Domain()) {
    }
    ContentPinLedger(const ContentPinLedger&) = delete;
    ContentPinLedger& operator=(const ContentPinLedger&) = delete;
    void SetReleaseObserver(void (*fn)(void*) noexcept, void* data) noexcept {
        observer_ = fn;
        observerData_ = data;
    }
    bool OnOwner() const noexcept {
        return owner_ == std::this_thread::get_id();
    }
    Core::RuntimeResult Claim(std::uint32_t entry, Asset::AssetScope scope, ContentClaim& out) {
        if (!OnOwner())
            return Fail(Core::RuntimeResultCode::ThreadViolation);
        if (!domain_ || entry >= entries_.size() || !scope.IsValid())
            return Fail(Core::RuntimeResultCode::InvalidArgument);
        auto& e = entries_[entry];
        if (!e.generation || e.retiring)
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
        for (std::uint32_t i = 0; i < claims_.size(); ++i) {
            auto& c = claims_[i];
            if (!c.active && c.generation) {
                c.active = true;
                c.entry = entry;
                c.entryGeneration = e.generation;
                c.scope = scope;
                e.active = true;
                ++e.claims;
                out = {domain_, i, c.generation};
                return Core::RuntimeResult::Success();
            }
        }
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    }
    bool Valid(ContentClaim c) const noexcept {
        return OnOwner() && c.domain == domain_ && c.index < claims_.size() &&
               claims_[c.index].active && claims_[c.index].generation == c.generation &&
               entries_[claims_[c.index].entry].generation == claims_[c.index].entryGeneration;
    }
    Core::RuntimeResult ReleaseClaim(ContentClaim& claim) {
        if (!OnOwner())
            return Fail(Core::RuntimeResultCode::ThreadViolation);
        if (!Valid(claim))
            return Fail(Core::RuntimeResultCode::Cancelled);
        auto& c = claims_[claim.index];
        --entries_[c.entry].claims;
        c.active = false;
        Advance(c.generation);
        claim = {};
        Notify();
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Pin(ContentClaim claim, ContentPin& out) {
        if (!Valid(claim))
            return Fail(OnOwner() ? Core::RuntimeResultCode::InvalidArgument
                                  : Core::RuntimeResultCode::ThreadViolation);
        return PinMany(&claim, 1, claims_[claim.index].scope, out);
    }
    Core::RuntimeResult PinMany(const ContentClaim* claims, std::size_t count,
                                Asset::AssetScope scope, ContentPin& out) {
        if (!OnOwner())
            return Fail(Core::RuntimeResultCode::ThreadViolation);
        if (out || count > 64 || (count && !claims) || !scope.IsValid())
            return Fail(Core::RuntimeResultCode::InvalidArgument);
        std::uint64_t mask = 0;
        GpuContentStore* resource = defaultResource_;
        for (std::size_t i = 0; i < count; ++i) {
            if (!Valid(claims[i]))
                return Fail(Core::RuntimeResultCode::Cancelled);
            auto entry = claims_[claims[i].index].entry;
            mask |= std::uint64_t(1) << entry;
            if (!resource)
                resource = entries_[entry].resource;
        }
        for (std::uint32_t i = 0; i < pins_.size(); ++i) {
            auto& p = pins_[i];
            if (p.active || !p.generation)
                continue;
            p.active = true;
            p.scope = scope;
            p.mask = mask;
            p.submission = 0;
            p.resource = resource;
            for (unsigned e = 0; e < 64; ++e)
                if (mask & (std::uint64_t(1) << e)) {
                    p.entries[e] = entries_[e].generation;
                    ++entries_[e].pins;
                }
            out.owner_ = this;
            out.index_ = i;
            out.generation_ = p.generation;
            return Core::RuntimeResult::Success();
        }
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    }
    Core::RuntimeResult Duplicate(const ContentPin& from, ContentPin& out) {
        if (!OnOwner())
            return Fail(Core::RuntimeResultCode::ThreadViolation);
        if (!Valid(from) || out)
            return Fail(Core::RuntimeResultCode::InvalidArgument);
        const auto old = pins_[from.index_];
        for (std::uint32_t i = 0; i < pins_.size(); ++i) {
            auto& p = pins_[i];
            if (!p.active && p.generation) {
                const auto generation = p.generation;
                p = old;
                p.generation = generation;
                for (unsigned e = 0; e < 64; ++e)
                    if (p.mask & (std::uint64_t(1) << e))
                        ++entries_[e].pins;
                out.owner_ = this;
                out.index_ = i;
                out.generation_ = generation;
                return Core::RuntimeResult::Success();
            }
        }
        return Fail(Core::RuntimeResultCode::CapacityExceeded);
    }
    bool Valid(const ContentPin& pin) const noexcept {
        if (!OnOwner() || pin.owner_ != this || pin.index_ >= pins_.size())
            return false;
        const auto& p = pins_[pin.index_];
        if (!p.active || p.generation != pin.generation_)
            return false;
        for (unsigned e = 0; e < 64; ++e)
            if ((p.mask & (std::uint64_t(1) << e)) && entries_[e].generation != p.entries[e])
                return false;
        return true;
    }
    bool Includes(const ContentPin& pin, std::uint32_t entry) const noexcept {
        return Valid(pin) && entry < 64 && (pins_[pin.index_].mask & (std::uint64_t(1) << entry));
    }
    Core::RuntimeResult Submit(const ContentPin& pin, std::uint64_t fence) {
        if (!OnOwner())
            return Fail(Core::RuntimeResultCode::ThreadViolation);
        if (!Valid(pin) || !fence)
            return Fail(Core::RuntimeResultCode::InvalidArgument);
        auto& ps = pins_[pin.index_];
        if (fence > ps.submission)
            ps.submission = fence;
        for (unsigned e = 0; e < 64; ++e)
            if (Includes(pin, e) && fence > entries_[e].fence)
                entries_[e].fence = fence;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Describe(const ContentPin& pin, ContentPinRecord& out) const noexcept {
        if (!OnOwner())
            return Fail(Core::RuntimeResultCode::ThreadViolation);
        if (!Valid(pin))
            return Fail(Core::RuntimeResultCode::InvalidArgument);
        const auto& p = pins_[pin.index_];
        out = {domain_, pin.index_, pin.generation_, p.scope, p.mask, p.entries, p.submission};
        return Core::RuntimeResult::Success();
    }
    bool EntryInfo(std::uint32_t entry, std::uint32_t& generation, std::uint32_t& claims,
                   std::uint32_t& pins, std::uint64_t& fence, bool& retiring,
                   bool& active) const noexcept {
        if (!OnOwner() || entry >= entries_.size())
            return false;
        const auto& e = entries_[entry];
        generation = e.generation;
        claims = e.claims;
        pins = e.pins;
        fence = e.fence;
        retiring = e.retiring;
        active = e.active;
        return true;
    }
    void SetDefaultResource(GpuContentStore* resource) noexcept {
        defaultResource_ = resource;
    }
    bool Unused(std::uint32_t entry, std::uint64_t completed) const noexcept {
        if (!OnOwner() || entry >= 64)
            return false;
        const auto& e = entries_[entry];
        return !e.claims && !e.pins && e.fence <= completed;
    }
    bool HeldWithoutClaim(std::uint32_t entry) const noexcept {
        return OnOwner() && entry < 64 && !entries_[entry].claims && entries_[entry].pins;
    }
    bool FenceWithoutClaim(std::uint32_t entry, std::uint64_t completed) const noexcept {
        return OnOwner() && entry < 64 && !entries_[entry].claims &&
               entries_[entry].fence > completed;
    }
    std::uint32_t ClaimEntry(ContentClaim c) const noexcept {
        return Valid(c) ? claims_[c.index].entry : UINT32_MAX;
    }
    void SetResource(std::uint32_t entry, GpuContentStore* resource) noexcept {
        if (OnOwner() && entry < entries_.size())
            entries_[entry].resource = resource;
    }
    void Retire(std::uint32_t entry) noexcept {
        if (OnOwner() && entry < entries_.size()) {
            entries_[entry].retiring = true;
            Notify();
        }
    }
    bool CanRelease(std::uint32_t entry, std::uint64_t completed) const noexcept {
        if (!OnOwner() || entry >= entries_.size())
            return false;
        const auto& e = entries_[entry];
        return e.active && e.retiring && !e.claims && !e.pins && e.fence <= completed;
    }
    bool ReleaseEntry(std::uint32_t entry, std::uint64_t completed) noexcept {
        if (!CanRelease(entry, completed))
            return false;
        auto& e = entries_[entry];
        e.active = e.retiring = false;
        e.fence = 0;
        e.resource = nullptr;
        Advance(e.generation);
        return true;
    }
    bool HasPins() const noexcept {
        for (const auto& p : pins_)
            if (p.active)
                return true;
        return false;
    }

private:
    static std::uint64_t Domain() noexcept {
        static std::atomic<std::uint64_t> next{1};
        auto n = next.load();
        while (n && n != UINT64_MAX) {
            if (next.compare_exchange_weak(n, n + 1))
                return n;
        }
        return 0;
    }
    static void Advance(std::uint32_t& n) noexcept {
        n = n == UINT32_MAX ? 0 : n + 1;
    }
    static Core::RuntimeResult Fail(Core::RuntimeResultCode code) {
        return Core::RuntimeResult::Failure(code, "RenderCore.Pin", "Content obligation rejected.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    void Notify() noexcept {
        if (observer_)
            observer_(observerData_);
    }
    void ReleasePin(std::uint32_t index, std::uint32_t generation) noexcept {
        if (!OnOwner())
            std::terminate();
        if (index >= pins_.size())
            return;
        auto& p = pins_[index];
        if (!p.active || p.generation != generation)
            return;
        for (unsigned e = 0; e < 64; ++e)
            if (p.mask & (std::uint64_t(1) << e))
                --entries_[e].pins;
        p.active = false;
        p.mask = 0;
        p.submission = 0;
        p.resource = nullptr;
        Advance(p.generation);
        Notify();
    }
    const std::thread::id owner_ = std::this_thread::get_id();
    const std::uint64_t domain_;
    std::array<Entry, 64> entries_{};
    std::array<ClaimSlot, 64> claims_{};
    std::array<PinSlot, 64> pins_{};
    GpuContentStore* defaultResource_ = nullptr;
    void (*observer_)(void*) noexcept = nullptr;
    void* observerData_ = nullptr;
};
inline ContentPin::operator bool() const noexcept {
    return owner_ && owner_->Valid(*this);
}
inline GpuContentStore* ContentPin::operator->() const noexcept {
    return *this ? owner_->pins_[index_].resource : nullptr;
}
inline Asset::AssetScope ContentPin::Scope() const noexcept {
    return *this ? owner_->pins_[index_].scope : Asset::AssetScope{};
}
inline void ContentPin::reset() noexcept {
    if (auto* p = std::exchange(owner_, nullptr))
        p->ReleasePin(index_, generation_);
}
}
