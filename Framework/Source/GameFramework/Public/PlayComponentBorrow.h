#pragma once
#include "PlayComponentTypes.h"
#include "ClassInfo.h"
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

namespace JetEngine::GameFramework {
namespace Detail {
class PlayComponentBorrowAccess {
    friend class PlayWorldState;
    friend class ::JetEngine::GameFramework::PlayObject;
    friend class ::JetEngine::GameFramework::PlayComponent;

protected:
    PlayComponentBorrowAccess() = default;
    PlayComponentBorrowAccess(PlayComponentBorrowAccess&& other) noexcept {
        *this = std::move(other);
    }
    PlayComponentBorrowAccess& operator=(PlayComponentBorrowAccess&& other) noexcept {
        if (this != &other) {
            key_ = other.key_;
            component_ = other.component_;
            requested_ = other.requested_;
            other.key_ = {};
            other.component_ = {};
            other.requested_ = nullptr;
        }
        return *this;
    }
    PlayComponentBorrowAccess(const PlayComponentBorrowAccess&) = delete;
    PlayComponentBorrowAccess& operator=(const PlayComponentBorrowAccess&) = delete;
    bool HasReference() const noexcept {
        return component_.IsValid();
    }
    using Visitor = Core::RuntimeResult (*)(ObjectRuntime::Object&, void*);
    Core::RuntimeResult UseErased(Visitor, void*) const; // implemented with Ready lookup, T020
private:
    AccessKey key_{};
    PlayComponentRef component_{};
    const ObjectRuntime::ClassInfo* requested_ = nullptr;
};
}
// A move-only callback borrow. Use revalidates issuer, epoch, type and both identities.
template <class T> class PlayComponentBorrow final : private Detail::PlayComponentBorrowAccess {
    friend class PlayObject;
    friend class PlayComponent;

public:
    PlayComponentBorrow() = default;
    PlayComponentBorrow(PlayComponentBorrow&&) noexcept = default;
    PlayComponentBorrow& operator=(PlayComponentBorrow&&) noexcept = default;
    PlayComponentBorrow(const PlayComponentBorrow&) = delete;
    PlayComponentBorrow& operator=(const PlayComponentBorrow&) = delete;
    explicit operator bool() const noexcept {
        return HasReference();
    }
    template <class Visitor> Core::RuntimeResult Use(Visitor&& visitor) const {
        using V = typename std::remove_reference<Visitor>::type;
        static_assert(std::is_same<typename std::invoke_result<Visitor, T&>::type,
                                   Core::RuntimeResult>::value,
                      "A component visitor returns RuntimeResult.");
        if constexpr (std::is_pointer<V>::value || std::is_member_pointer<V>::value) {
            if (!visitor)
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                    "Play.Component.Borrow", "Visitor is empty.");
        }
        return UseErased(
            +[](ObjectRuntime::Object& object, void* data) {
                return std::invoke(*static_cast<V*>(data), static_cast<T&>(object));
            },
            const_cast<void*>(static_cast<const void*>(std::addressof(visitor))));
    }
    template <class Fn> Core::RuntimeResult With(Fn&& fn) const {
        using FnType = typename std::remove_reference<Fn>::type;
        using Ret = std::invoke_result_t<Fn, T&>;
        if constexpr (std::is_pointer<FnType>::value || std::is_member_pointer<FnType>::value) {
            if (!fn)
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                    "Play.Component.Borrow", "Visitor is empty.");
        }
        if constexpr (std::is_void_v<Ret>) {
            return UseErased(
                +[](ObjectRuntime::Object& object, void* data) -> Core::RuntimeResult {
                    std::invoke(*static_cast<FnType*>(data), static_cast<T&>(object));
                    return Core::RuntimeResult::Success();
                },
                const_cast<void*>(static_cast<const void*>(std::addressof(fn))));
        } else {
            static_assert(std::is_same_v<Ret, Core::RuntimeResult>,
                          "With callback must return void or Core::RuntimeResult.");
            return UseErased(
                +[](ObjectRuntime::Object& object, void* data) -> Core::RuntimeResult {
                    return std::invoke(*static_cast<FnType*>(data), static_cast<T&>(object));
                },
                const_cast<void*>(static_cast<const void*>(std::addressof(fn))));
        }
    }

private:
    explicit PlayComponentBorrow(Detail::PlayComponentBorrowAccess&& access) noexcept
        : Detail::PlayComponentBorrowAccess(std::move(access)) {
    }
};
template <class T> struct PlayComponentLookup final {
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    PlayComponentRef component{};
    PlayReferenceState state = PlayReferenceState::Expired;
    PlayComponentBorrow<T> borrow;
    explicit operator bool() const noexcept {
        return result.Succeeded();
    }
    template <class Fn> Core::RuntimeResult With(Fn&& fn) const {
        if (!result)
            return result;
        if (!borrow)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                                "Play.Component.Borrow", "Component is not ready.");
        return borrow.With(std::forward<Fn>(fn));
    }
};
}
