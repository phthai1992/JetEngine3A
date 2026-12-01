#pragma once
#include "PlayTypes.h"
#include "ClassInfo.h"
#include <type_traits>
#include <utility>
#include <memory>
#include <functional>

namespace JetEngine::GameFramework {
namespace Detail {
class PlayBorrowAccess {
    friend class ::JetEngine::GameFramework::PlayWorld;
    friend class ::JetEngine::GameFramework::PlayLevel;
    friend class ::JetEngine::GameFramework::PlayComponent;
    friend class PlayWorldState;

protected:
    using Visitor = Core::RuntimeResult (*)(ObjectRuntime::Object&, void*);
    PlayBorrowAccess() = default;
    PlayBorrowAccess(PlayBorrowAccess&&) noexcept;
    PlayBorrowAccess& operator=(PlayBorrowAccess&&) noexcept;
    PlayBorrowAccess(const PlayBorrowAccess&) = delete;
    PlayBorrowAccess& operator=(const PlayBorrowAccess&) = delete;
    Core::RuntimeResult UseErased(Visitor, void*) const;
    bool HasReference() const noexcept {
        return object_.IsValid();
    }

private:
    AccessKey key_{};
    PlayObjectRef object_{};
    const ObjectRuntime::ClassInfo* requested_ = nullptr;
};
}
template <class T> class PlayObjectBorrow final : private Detail::PlayBorrowAccess {
    friend class PlayWorld;
    friend class PlayLevel;
    friend class PlayComponent;

public:
    PlayObjectBorrow() = default;
    PlayObjectBorrow(PlayObjectBorrow&&) noexcept = default;
    PlayObjectBorrow& operator=(PlayObjectBorrow&&) noexcept = default;
    PlayObjectBorrow(const PlayObjectBorrow&) = delete;
    PlayObjectBorrow& operator=(const PlayObjectBorrow&) = delete;
    // Presence of a token only. Use rechecks scope/epoch/type/readiness.
    explicit operator bool() const noexcept {
        return HasReference();
    }
    template <class V> Core::RuntimeResult Use(V&& visitor) const {
        using VisitorType = typename std::remove_reference<V>::type;
        static_assert(
            std::is_same<typename std::invoke_result<V, T&>::type, Core::RuntimeResult>::value,
            "A borrow visitor returns RuntimeResult.");
        if constexpr (std::is_pointer<VisitorType>::value ||
                      std::is_member_pointer<VisitorType>::value) {
            if (!visitor)
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                    "Play.Borrow", "Visitor is empty.");
        }
        return UseErased(
            +[](ObjectRuntime::Object& object, void* state) {
                return std::invoke(*static_cast<VisitorType*>(state), static_cast<T&>(object));
            },
            const_cast<void*>(static_cast<const void*>(std::addressof(visitor))));
    }

private:
    explicit PlayObjectBorrow(Detail::PlayBorrowAccess&& access) noexcept
        : Detail::PlayBorrowAccess(std::move(access)) {
    }
};
template <class T> struct PlayLookup final {
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    PlayObjectRef object{};
    PlayReferenceState state = PlayReferenceState::Expired;
    PlayObjectBorrow<T> borrow;
    explicit operator bool() const noexcept {
        return result.Succeeded();
    }
};
} // namespace JetEngine::GameFramework
