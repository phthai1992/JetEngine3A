#pragma once
// @je-contract: Docs/Architecture/Contracts/gameplay-lifecycle.md | @je-adr: 0024, 0036, 0040
#include "PlayTypes.h"
#include "PlayLevel.h"
#include "PlayObjectBorrow.h"
#include <tuple>
#include <string_view>

namespace JetEngine::GameFramework {
class PlayObject;
class PlayGame;
class PlayComponentRef;
// Copyable application-root borrow, bound to one World/session. Operations
// validate thread, scope and current stage before provider access. Retention
// never extends World lifetime or rebinds to a replacement. Use after complete
// application-root destruction is outside the supported native borrow scope.
class PlayWorld final {
    friend struct Detail::PlayInternalAccess;

public:
    PlayWorld() = default;
    bool IsOpen() const noexcept;
    PlayLevel PersistentLevel() const noexcept;
    // Requests queue intent; copied views remain valid until a later transition.
    PlayContentResult LoadLevel(std::string_view slotKey) const;
    // Minimum Loaded preparation: no objects/hooks and no Active downgrade.
    PlayContentResult PreloadLevel(std::string_view slotKey) const;
    PlayContentResult UnloadLevel(std::string_view slotKey) const;
    Core::RuntimeResult LevelStatus(std::string_view slotKey, PlayLevelStatus& out) const;
    Core::RuntimeResult RequestStatus(PlayContentRequestId, PlayLevelStatus& out) const;
    Core::RuntimeResult GetLevel(std::string_view slotKey, PlayLevel& out) const;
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
    PlayCreateResult CreateByName(std::string_view typeName, const PlaySpawnDesc&) const;
    PlayInspectResult Inspect(PlayObjectRef) const;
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
    PlayRequestResult RequestDestroy(PlayObjectRef) const;
    Core::RuntimeResult StartupVisual(PlayVisual& out) const;
    Core::RuntimeResult AvailableVisuals(PlayVisualChoices&) const;
    Core::RuntimeResult SetViewpoint(PlayViewpoint) const;
    Core::RuntimeResult ClearViewpoint() const;
    // Explicit Ready camera selection replaces the legacy owner/lens lane.
    // Candidate/cleanup callbacks cannot change the global view. ClearCamera
    // clears either lane; adding/configuring a camera never selects it.
    Core::RuntimeResult SetCamera(PlayComponentRef) const;
    Core::RuntimeResult SetActiveCamera(PlayComponentRef cameraComp) const;
    Core::RuntimeResult SetActiveCamera(PlayObjectRef cameraOwner) const;
    Core::RuntimeResult ClearCamera() const;

private:
    using Factory = Core::Owned<ObjectRuntime::Object> (*)(void*);
    PlayCreateResult CreateErased(const ObjectRuntime::ClassInfo&, std::size_t,
                                  const PlaySpawnDesc&, Factory, void*) const;
    PlayInspectResult FindErased(PlayObjectRef, const ObjectRuntime::ClassInfo&,
                                 Detail::PlayBorrowAccess&) const;
    Detail::AccessKey key_{};
};
} // namespace JetEngine::GameFramework
