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
    friend struct PlayInternalAccess;

public:
    PlayBorrowAccess() = default;
    PlayBorrowAccess(PlayBorrowAccess&&) noexcept;
    PlayBorrowAccess& operator=(PlayBorrowAccess&&) noexcept;
    PlayBorrowAccess(const PlayBorrowAccess&) = delete;
    PlayBorrowAccess& operator=(const PlayBorrowAccess&) = delete;

protected:
    using Visitor = Core::RuntimeResult (*)(ObjectRuntime::Object&, void*);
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
    template <class Fn> Core::RuntimeResult With(Fn&& fn) const {
        using FnType = typename std::remove_reference<Fn>::type;
        using Ret = std::invoke_result_t<Fn, T&>;
        if constexpr (std::is_pointer<FnType>::value || std::is_member_pointer<FnType>::value) {
            if (!fn)
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                    "Play.Borrow", "Visitor is empty.");
        }
        if constexpr (std::is_void_v<Ret>) {
            return UseErased(
                +[](ObjectRuntime::Object& object, void* state) -> Core::RuntimeResult {
                    std::invoke(*static_cast<FnType*>(state), static_cast<T&>(object));
                    return Core::RuntimeResult::Success();
                },
                const_cast<void*>(static_cast<const void*>(std::addressof(fn))));
        } else {
            static_assert(std::is_same_v<Ret, Core::RuntimeResult>,
                          "With callback must return void or Core::RuntimeResult.");
            return UseErased(
                +[](ObjectRuntime::Object& object, void* state) -> Core::RuntimeResult {
                    return std::invoke(*static_cast<FnType*>(state), static_cast<T&>(object));
                },
                const_cast<void*>(static_cast<const void*>(std::addressof(fn))));
        }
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
    template <class Fn> Core::RuntimeResult With(Fn&& fn) const {
        if (!result)
            return result;
        if (!borrow)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                "Play.Borrow", "Object is not ready.");
        return borrow.With(std::forward<Fn>(fn));
    }
};
} // namespace JetEngine::GameFramework
