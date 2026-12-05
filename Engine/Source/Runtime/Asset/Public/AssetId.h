#pragma once
// @je-contract: Docs/Architecture/Contracts/assets-and-resources.md | @je-adr: 0016, 0037
#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace JetEngine::Asset {
struct AssetId final {
    std::array<std::uint8_t, 16> bytes{};
    [[nodiscard]] bool IsValid() const noexcept;
    friend bool operator==(const AssetId& a, const AssetId& b) noexcept {
        return a.bytes == b.bytes;
    }
    friend bool operator!=(const AssetId& a, const AssetId& b) noexcept {
        return !(a == b);
    }
};
struct ContentKey final {
    std::array<std::uint8_t, 32> bytes{};
    [[nodiscard]] bool IsValid() const noexcept;
    friend bool operator==(const ContentKey& a, const ContentKey& b) noexcept {
        return a.bytes == b.bytes;
    }
    friend bool operator!=(const ContentKey& a, const ContentKey& b) noexcept {
        return !(a == b);
    }
};
[[nodiscard]] bool TryParseAssetId(std::string_view text, AssetId& output) noexcept;
[[nodiscard]] std::string ToString(const AssetId& id);
[[nodiscard]] bool TryParseContentKey(std::string_view text, ContentKey& output) noexcept;
[[nodiscard]] std::string ToString(const ContentKey& key);
} // namespace JetEngine::Asset
