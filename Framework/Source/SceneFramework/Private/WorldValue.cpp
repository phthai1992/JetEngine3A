#include "WorldValue.h"
#include <cstring>
#include <cmath>
namespace JetEngine::SceneFramework {
namespace {
std::uint32_t U32(const std::uint8_t* p) noexcept {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) |
           (std::uint32_t(p[3]) << 24);
}
bool Scan(const std::uint8_t* p, std::size_t n, std::size_t& used, unsigned depth,
          std::uint32_t& nodes) noexcept {
    if (!n || depth > 16 || ++nodes > 131072)
        return false;
    used = 1;
    auto take = [&](std::size_t count) {
        if (count > n - used)
            return false;
        used += count;
        return true;
    };
    switch (*p) {
    case 1:
        return take(1) && p[1] <= 1;
    case 2:
        return take(8);
    case 3: {
        if (!take(8))
            return false;
        std::uint64_t bits = 0;
        for (unsigned i = 0; i < 8; ++i)
            bits |= std::uint64_t(p[i + 1]) << (8 * i);
        double number;
        std::memcpy(&number, &bits, 8);
        return std::isfinite(number);
    }
    case 4: {
        if (!take(4))
            return false;
        auto count = U32(p + 1);
        if (count > 4096 || !take(count))
            return false;
        return ValidUtf8({reinterpret_cast<const char*>(p + 5), count});
    }
    case 5:
    case 6: {
        if (!take(4))
            return false;
        const auto count = U32(p + 1);
        if (count > 131072 || count > (n - used) / (*p == 6 ? 6 : 1))
            return false;
        std::string_view previous;
        for (std::uint32_t i = 0; i < count; ++i) {
            if (*p == 6) {
                auto start = used;
                if (!take(4))
                    return false;
                auto length = U32(p + start);
                if (length > 64 || !take(length))
                    return false;
                std::string_view key(reinterpret_cast<const char*>(p + start + 4), length);
                if (!ValidUtf8(key) || (i && key <= previous))
                    return false;
                previous = key;
            }
            std::size_t size = 0;
            if (!Scan(p + used, n - used, size, depth + 1, nodes) || !take(size))
                return false;
        }
        return true;
    }
    default:
        return false;
    }
}
std::size_t Length(Asset::ByteView b) noexcept {
    std::size_t length = 0;
    std::uint32_t nodes = 0;
    return Scan(b.data, b.size, length, 0, nodes) ? length : 0;
}
}
Core::RuntimeResult DocumentError(std::string_view field, Core::RuntimeResultCode code) {
    return Core::RuntimeResult::Failure(code, "Scene.Document", std::string(field.substr(0, 192)),
                                        Core::RuntimeResultSeverity::Recoverable);
}
bool CanonicalId(std::string_view value, Asset::AssetId& out) noexcept {
    if (value.size() != 36)
        return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (value[i] != '-')
                return false;
        } else if (!((value[i] >= '0' && value[i] <= '9') || (value[i] >= 'a' && value[i] <= 'f')))
            return false;
    }
    Asset::AssetId id;
    if (!Asset::TryParseAssetId(value, id) || !id.IsValid())
        return false;
    out = id;
    return true;
}
bool ValidUtf8(std::string_view text) noexcept {
    std::size_t i = 0;
    while (i < text.size()) {
        auto c = static_cast<unsigned char>(text[i++]);
        if (c < 0x80)
            continue;
        unsigned more;
        std::uint32_t cp;
        if (c >= 0xc2 && c <= 0xdf) {
            more = 1;
            cp = c & 31;
        } else if (c >= 0xe0 && c <= 0xef) {
            more = 2;
            cp = c & 15;
        } else if (c >= 0xf0 && c <= 0xf4) {
            more = 3;
            cp = c & 7;
        } else
            return false;
        if (more > text.size() - i)
            return false;
        for (unsigned k = 0; k < more; ++k) {
            auto next = static_cast<unsigned char>(text[i++]);
            if ((next & 0xc0) != 0x80)
                return false;
            cp = (cp << 6) | (next & 63);
        }
        if ((more == 1 && cp < 0x80) || (more == 2 && cp < 0x800) || (more == 3 && cp < 0x10000) ||
            cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff))
            return false;
    }
    return true;
}
Core::RuntimeResult DecodeWorldValue(Asset::ByteView bytes, WorldValue& out) {
    std::size_t used = 0;
    std::uint32_t nodes = 0;
    if (!bytes.data || bytes.size > 1024 * 1024 || !Scan(bytes.data, bytes.size, used, 0, nodes) ||
        used != bytes.size)
        return DocumentError("DVAL: invalid canonical value, UTF-8, size or depth");
    out = WorldValue(bytes);
    return Core::RuntimeResult::Success();
}
WorldValueKind WorldValue::Kind() const noexcept {
    return bytes_.data ? static_cast<WorldValueKind>(*bytes_.data) : WorldValueKind::Invalid;
}
bool WorldValue::Boolean(bool& out) const noexcept {
    if (Kind() != WorldValueKind::Boolean)
        return false;
    out = bytes_.data[1] != 0;
    return true;
}
bool WorldValue::Integer(std::int64_t& out) const noexcept {
    if (Kind() != WorldValueKind::Integer)
        return false;
    std::uint64_t v = 0;
    for (unsigned i = 0; i < 8; ++i)
        v |= std::uint64_t(bytes_.data[i + 1]) << (8 * i);
    std::memcpy(&out, &v, 8);
    return true;
}
bool WorldValue::Number(double& out) const noexcept {
    std::int64_t integer;
    if (Integer(integer)) {
        out = static_cast<double>(integer);
        return true;
    }
    if (Kind() != WorldValueKind::Number)
        return false;
    std::uint64_t bits = 0;
    for (unsigned i = 0; i < 8; ++i)
        bits |= std::uint64_t(bytes_.data[i + 1]) << (8 * i);
    std::memcpy(&out, &bits, 8);
    return true;
}
bool WorldValue::String(std::string_view& out) const noexcept {
    if (Kind() != WorldValueKind::String)
        return false;
    out = {reinterpret_cast<const char*>(bytes_.data + 5), U32(bytes_.data + 1)};
    return true;
}
std::uint32_t WorldValue::Size() const noexcept {
    return Kind() == WorldValueKind::Table || Kind() == WorldValueKind::Array ? U32(bytes_.data + 1)
                                                                              : 0;
}
WorldValue WorldValue::At(std::uint32_t index) const noexcept {
    if (index >= Size())
        return {};
    auto at = std::size_t(5);
    for (std::uint32_t i = 0; i <= index; ++i) {
        if (Kind() == WorldValueKind::Table) {
            auto length = U32(bytes_.data + at);
            at += 4 + length;
        }
        auto length = Length({bytes_.data + at, bytes_.size - at});
        if (i == index)
            return WorldValue({bytes_.data + at, length});
        at += length;
    }
    return {};
}
std::string_view WorldValue::Key(std::uint32_t index) const noexcept {
    if (Kind() != WorldValueKind::Table || index >= Size())
        return {};
    auto at = std::size_t(5);
    for (std::uint32_t i = 0; i <= index; ++i) {
        auto length = U32(bytes_.data + at);
        if (i == index)
            return {reinterpret_cast<const char*>(bytes_.data + at + 4), length};
        at += 4 + length;
        at += Length({bytes_.data + at, bytes_.size - at});
    }
    return {};
}
WorldValue WorldValue::Get(std::string_view key) const noexcept {
    if (Kind() != WorldValueKind::Table)
        return {};
    for (std::uint32_t i = 0; i < Size(); ++i) {
        auto current = Key(i);
        if (current == key)
            return At(i);
        if (current > key)
            break;
    }
    return {};
}
}
