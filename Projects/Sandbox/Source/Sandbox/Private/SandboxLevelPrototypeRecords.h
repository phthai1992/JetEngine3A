#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace JetEngine::Sandbox::LevelPrototype {
// Project-only prototype protocol, not the shared World/Level wire format.
struct Record {
    std::uint32_t id = 0, room = 0;
    float x = 0, y = 0, z = 0, speed = 0;
};
struct Records {
    std::uint32_t count = 0;
    std::array<Record, 8> objects{};
};
struct Witness {
    bool complete = false;
    std::uint32_t loads = 0, unloads = 0, frames = 0;
};
bool Decode(const std::uint8_t*, std::size_t, Records&) noexcept;
bool ReadPrototype(Records&);
}
