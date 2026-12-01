#include "AssetId.h"
#include "CookedPayload.h"
#include <cstring>

namespace JetEngine::Asset {
namespace {
int Hex(char value) noexcept {
    if (value >= '0' && value <= '9') {
        return value - '0';
    }
    if (value >= 'a' && value <= 'f') {
        return value - 'a' + 10;
    }
    if (value >= 'A' && value <= 'F') {
        return value - 'A' + 10;
    }
    return -1;
}
template <std::size_t N> std::string Encode(const std::array<std::uint8_t, N>& bytes, bool uuid) {
    constexpr char hex[] = "0123456789abcdef";
    std::string result;
    result.reserve(uuid ? 36 : N * 2);
    for (std::size_t index = 0; index < N; ++index) {
        if (uuid && (index == 4 || index == 6 || index == 8 || index == 10)) {
            result += '-';
        }
        result += hex[bytes[index] >> 4];
        result += hex[bytes[index] & 15];
    }
    return result;
}
}
bool AssetId::IsValid() const noexcept {
    for (auto byte : bytes) {
        if (byte) {
            return true;
        }
    }
    return false;
}
bool ContentKey::IsValid() const noexcept {
    for (auto byte : bytes) {
        if (byte) {
            return true;
        }
    }
    return false;
}
bool TryParseAssetId(std::string_view text, AssetId& output) noexcept {
    if (text.size() != 36) {
        return false;
    }
    AssetId candidate;
    std::size_t offset = 0;
    for (std::size_t index = 0; index < candidate.bytes.size(); ++index) {
        if (index == 4 || index == 6 || index == 8 || index == 10) {
            if (text[offset++] != '-') {
                return false;
            }
        }
        const int high = Hex(text[offset++]), low = Hex(text[offset++]);
        if (high < 0 || low < 0) {
            return false;
        }
        candidate.bytes[index] = static_cast<std::uint8_t>((high << 4) | low);
    }
    if (!candidate.IsValid()) {
        return false;
    }
    output = candidate;
    return true;
}
bool TryParseContentKey(std::string_view text, ContentKey& output) noexcept {
    if (text.size() != 64) {
        return false;
    }
    ContentKey candidate;
    for (std::size_t index = 0; index < candidate.bytes.size(); ++index) {
        const int high = Hex(text[index * 2]), low = Hex(text[index * 2 + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        candidate.bytes[index] = static_cast<std::uint8_t>((high << 4) | low);
    }
    if (!candidate.IsValid()) {
        return false;
    }
    output = candidate;
    return true;
}
std::string ToString(const AssetId& id) {
    return Encode(id.bytes, true);
}
std::string ToString(const ContentKey& key) {
    return Encode(key.bytes, false);
}
bool IsPortableCookedPath(const char* path) noexcept {
    if (!path || !*path || std::strlen(path) > 512) {
        return false;
    }
    const char* segment = path;
    for (const char* current = path;; ++current) {
        const auto ch = static_cast<unsigned char>(*current);
        if (ch == '/' || ch == 0) {
            const auto length = current - segment;
            if (length == 0 || (length == 1 && *segment == '.') ||
                (length == 2 && segment[0] == '.' && segment[1] == '.')) {
                return false;
            }
            if (ch == 0) {
                return true;
            }
            segment = current + 1;
        } else if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                     (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' || ch == '-')) {
            return false;
        }
    }
}
} // namespace JetEngine::Asset
