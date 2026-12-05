#pragma once
// @je-contract: Docs/Architecture/Contracts/object-runtime.md | @je-adr: 0011, 0012, 0013
#include <cstdint>
#include <functional>

namespace JetEngine::ObjectRuntime {
// Process-local observation value (ADR-0013), never a serialized identifier.
// Domain is never reused, including after table/session destruction.
struct ObjectId final {
    std::uint64_t domain = 0;
    std::uint32_t index = 0;
    std::uint32_t generation = 0;
    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return domain != 0 && generation != 0;
    }
    friend constexpr bool operator==(ObjectId a, ObjectId b) noexcept {
        return a.domain == b.domain && a.index == b.index && a.generation == b.generation;
    }
    friend constexpr bool operator!=(ObjectId a, ObjectId b) noexcept {
        return !(a == b);
    }
};
static_assert(sizeof(ObjectId) == 16, "ADR-0013 requires a 16-byte ObjectId.");
} // namespace JetEngine::ObjectRuntime

namespace std {
template <> struct hash<JetEngine::ObjectRuntime::ObjectId> {
    size_t operator()(JetEngine::ObjectRuntime::ObjectId id) const noexcept {
        const auto slot = (static_cast<uint64_t>(id.index) << 32) | id.generation;
        const auto domain = hash<uint64_t>{}(id.domain);
        return domain ^ (hash<uint64_t>{}(slot) + static_cast<size_t>(0x9e3779b9U) + (domain << 6) +
                         (domain >> 2));
    }
};
}
