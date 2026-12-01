#pragma once
#include "CookedPayload.h"
#include <string_view>
namespace JetEngine::SceneFramework {
enum class WorldValueKind : std::uint8_t {
    Invalid = 0,
    Boolean = 1,
    Integer = 2,
    Number = 3,
    String = 4,
    Array = 5,
    Table = 6
};
// Immutable call/plan-borrowed canonical bytes. Copying a view owns no memory;
// every child expires with its input/PreparedLevel. No native object pointers.
class WorldValue final {
public:
    WorldValue() = default;
    WorldValueKind Kind() const noexcept;
    bool Boolean(bool&) const noexcept;
    bool Integer(std::int64_t&) const noexcept;
    bool Number(double&) const noexcept;
    bool String(std::string_view&) const noexcept;
    std::uint32_t Size() const noexcept;
    WorldValue At(std::uint32_t) const noexcept;
    WorldValue Get(std::string_view) const noexcept;
    std::string_view Key(std::uint32_t) const noexcept;
    Asset::ByteView Bytes() const noexcept {
        return bytes_;
    }
    explicit operator bool() const noexcept {
        return bytes_.data != nullptr;
    }

private:
    friend Core::RuntimeResult DecodeWorldValue(Asset::ByteView, WorldValue&);
    explicit WorldValue(Asset::ByteView b) : bytes_(b) {
    }
    Asset::ByteView bytes_{};
};
bool ValidUtf8(std::string_view) noexcept;
// <=1 MiB, <=131072 nodes, depth <=16; validates every byte before issuing a
// view. Rejection leaves out unchanged and allocates no input-sized storage.
Core::RuntimeResult DecodeWorldValue(Asset::ByteView, WorldValue& out);
Core::RuntimeResult
DocumentError(std::string_view field,
              Core::RuntimeResultCode code = Core::RuntimeResultCode::DataInvalid);
bool CanonicalId(std::string_view, Asset::AssetId&) noexcept;
}
