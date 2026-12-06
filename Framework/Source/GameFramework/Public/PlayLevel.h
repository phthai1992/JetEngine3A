#pragma once
// @je-contract: Docs/Architecture/Contracts/level-management.md | @je-adr: 0025, 0026, 0040
#include "PlayTypes.h"
#include "PlayObjectBorrow.h"
#include "PreparedModel.h"
#include <tuple>
#include <string_view>
namespace JetEngine::GameFramework {
// Checked non-owning Level access. Copies allocate/pin nothing. Supported use
// ends at application-root destruction; close never rebinds an old generation.
class PlayLevel final {
    friend class Detail::PlayWorldState;
    friend class PlayWorld;

public:
    PlayLevel() = default;
    PlayLevelRef Reference() const noexcept {
        return ref_;
    }
    bool IsOpen() const noexcept;
    // Queues a render gate for the next WorldTransition; member flags and
    // update/lifecycle permission remain unchanged. No visible-capture promise.
    Core::RuntimeResult SetVisible(bool) const;
    Core::RuntimeResult AvailableVisuals(PlayVisualChoices&) const;
    template <class T, class... A>
    PlayCreateResult Create(const PlaySpawnDesc& desc, A&&... args) const {
        static_assert(std::is_base_of<PlayObject, T>::value, "Create requires PlayObject.");
        static_assert(std::is_same<typename T::JetDeclaredClass, T>::value,
                      "Type needs its own JET_OBJECT_BODY.");
        auto arguments = std::forward_as_tuple(std::forward<A>(args)...);
        using Arguments = decltype(arguments);
        return CreateErased(
            T::StaticClass(), sizeof(T), desc,
            +[](void* state) -> Core::Owned<ObjectRuntime::Object> {
                return std::apply(
                    [](auto&&... values) -> Core::Owned<ObjectRuntime::Object> {
                        return Core::Owned<ObjectRuntime::Object>(
                            new T(std::forward<decltype(values)>(values)...));
                    },
                    std::move(*static_cast<Arguments*>(state)));
            },
            &arguments);
    }
    PlayCreateResult CreateByName(std::string_view, const PlaySpawnDesc&) const;
    Core::RuntimeResult FindPreparedModel(Asset::AssetId, PreparedModelRef&) const;
    Core::RuntimeResult GetPreparedModelInfo(PreparedModelRef, PreparedModelInfo&) const;
    PlayModelCreateResult CreateModel(PreparedModelRef, const PlayModelDesc& = {}) const;
    PlayInspectResult Inspect(PlayObjectRef) const;
    PlayRequestResult RequestDestroy(PlayObjectRef) const;
    template <class T> PlayLookup<T> Find(PlayObjectRef ref) const {
        static_assert(std::is_base_of<PlayObject, T>::value, "Find requires PlayObject.");
        static_assert(std::is_same<typename T::JetDeclaredClass, T>::value,
                      "Type needs its own JET_OBJECT_BODY.");
        Detail::PlayBorrowAccess access;
        auto inspected = FindErased(ref, T::StaticClass(), access);
        PlayLookup<T> result;
        result.result = std::move(inspected.result);
        result.object = inspected.object;
        result.state = inspected.state;
        if (result.result && result.state == PlayReferenceState::Ready)
            result.borrow = PlayObjectBorrow<T>(std::move(access));
        return result;
    }
    template <class T, class Fn> Core::RuntimeResult With(PlayObjectRef ref, Fn&& fn) const {
        return Find<T>(ref).With(std::forward<Fn>(fn));
    }

private:
    using Factory = Core::Owned<ObjectRuntime::Object> (*)(void*);
    PlayCreateResult CreateErased(const ObjectRuntime::ClassInfo&, std::size_t,
                                  const PlaySpawnDesc&, Factory, void*) const;
    PlayInspectResult FindErased(PlayObjectRef, const ObjectRuntime::ClassInfo&,
                                 Detail::PlayBorrowAccess&) const;
    Detail::AccessKey key_{};
    PlayLevelRef ref_{};
};
}
