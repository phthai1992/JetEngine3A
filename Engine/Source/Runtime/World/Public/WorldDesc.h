#pragma once

#include <cstdint>
#include <string>

namespace JetEngine::World {

// Value describing which World to open. Copied by the request; never retained by
// reference. The engine never interprets userTag.
struct WorldDesc final {
    std::string name;
    std::uint64_t userTag = 0;

    [[nodiscard]] bool IsUsable() const noexcept {
        return !name.empty();
    }
};

} // namespace JetEngine::World
