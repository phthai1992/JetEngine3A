#pragma once
#include "ClassInfo.h"
#include "PlayWorld.h"
#include "PlayLevelManager.h"
#include "PlayInput.h"
#include "PlayComponent.h"
#include "ComponentBuilder.h"

namespace JetEngine::GameFramework {
namespace Detail {
class PlayDispatcher;
}
class IPlayLevelContentSession;
class PlayObject : public ObjectRuntime::Object {
    JET_OBJECT_BODY(PlayObject, ObjectRuntime::Object)
public:
    ~PlayObject() override = default; // native destruction never dispatches lifecycle
    PlayWorld GetWorld() const noexcept;
    PlayLevel GetLevel() const noexcept;
    PlayLevelManager GetLevelManager() const noexcept;
    PlayLevelManager Levels() const noexcept {
        return GetLevelManager();
    }
    PlayRequestResult RequestDestroy();
    Core::RuntimeResult SetUpdateEnabled(bool);
    Core::RuntimeResult SetVisible(bool);
    Core::RuntimeResult GetTransform(Math::Transform& out) const;
    Core::RuntimeResult SetTransform(const Math::Transform&);
    Core::RuntimeResult SetVisual(PlayVisual);
    Core::RuntimeResult ClearVisual();
    Core::RuntimeResult GetVisualStatus(PlayVisualStatus& out) const;
    PlayInputView Input() const noexcept;
    PlayEndReason EndingReason() const noexcept {
        return ending_;
    }
    template <class T, class... Args>
    PlayComponentCreateResult AddComponent(const ComponentSpawnDesc& desc, Args&&... args) {
        static_assert(std::is_base_of<PlayComponent, T>::value, "Add requires PlayComponent.");
        static_assert(std::is_same<typename T::JetDeclaredClass, T>::value,
                      "Type needs its own JET_OBJECT_BODY.");
        auto values = std::forward_as_tuple(std::forward<Args>(args)...);
        using A = decltype(values);
        return AddComponentErased(
            T::StaticClass(), sizeof(T), desc,
            +[](void* data) -> Core::Owned<ObjectRuntime::Object> {
                return std::apply(
                    [](auto&&... a) -> Core::Owned<ObjectRuntime::Object> {
                        return Core::Owned<ObjectRuntime::Object>(
                            new T(std::forward<decltype(a)>(a)...));
                    },
                    std::move(*static_cast<A*>(data)));
            },
            &values);
    }
    PlayComponentInspectResult InspectComponent(PlayComponentRef) const;
    // Logical Ending is immediate; hooks/native release wait for a safe boundary.
    PlayRequestResult
        RequestRemoveComponent(PlayComponentRef,
                               ComponentRemovalPolicy = ComponentRemovalPolicy::RejectChildren);
    template <class T> PlayComponentLookup<T> FindComponent(PlayComponentRef ref) const {
        return ComponentLookup<T>(ref, {}, false);
    }
    template <class T> PlayComponentLookup<T> FindComponentByKey(std::string_view key) const {
        return ComponentLookup<T>({}, key, true);
    }
    template <class T, class Fn>
    Core::RuntimeResult WithComponent(PlayComponentRef ref, Fn&& fn) const {
        return FindComponent<T>(ref).With(std::forward<Fn>(fn));
    }
    template <class T, class Fn>
    Core::RuntimeResult WithComponent(std::string_view key, Fn&& fn) const {
        return FindComponentByKey<T>(key).With(std::forward<Fn>(fn));
    }
    template <class T>
    PlayComponentListResult FindComponents(PlayComponentRef* out, std::size_t capacity) const {
        static_assert(std::is_base_of<PlayComponent, T>::value, "List requires PlayComponent.");
        static_assert(std::is_same<typename T::JetDeclaredClass, T>::value,
                      "Type needs its own JET_OBJECT_BODY.");
        return ListComponentsErased(T::StaticClass(), out, capacity);
    }
    // Copied same-owner inspection, including Ending; no instance borrow.
    Core::RuntimeResult GetComponentDiagnostic(PlayComponentRef, ComponentDiagnosticStatus&) const;
    // Copied retained topology result; Ending targets require no borrow.
    // Reaped or evicted tokens return NotFound without changing out.
    Core::RuntimeResult QueryComponentOperation(ComponentOperationToken,
                                                ComponentOperationStatus& out) const;
    PlayComponentRef GetRootComponent() const noexcept;

protected:
    PlayObject() = default;
    virtual Core::RuntimeResult OnCompose(ComponentBuilder&) {
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnPrepare() {
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnStart() {
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnUpdate(float) {
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnStop(PlayEndReason) {
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnRelease() {
        return Core::RuntimeResult::Success();
    }

private:
    friend struct Detail::PlayInternalAccess;
    friend struct Detail::PlayComponentTestAccess;
    friend class IPlayPreparedModelSession;
    using ComponentFactory = Core::Owned<ObjectRuntime::Object> (*)(void*);
    static Core::Owned<ObjectRuntime::Object> CreateDefaultHostObject(void*) {
        return Core::Owned<ObjectRuntime::Object>(new PlayObject);
    }
    PlayComponentCreateResult AddComponentErased(const ObjectRuntime::ClassInfo&, std::size_t,
                                                 const ComponentSpawnDesc&, ComponentFactory,
                                                 void*);
    PlayComponentInspectResult FindComponentErased(PlayComponentRef, std::string_view, bool,
                                                   const ObjectRuntime::ClassInfo&,
                                                   Detail::PlayComponentBorrowAccess&) const;
    PlayComponentListResult ListComponentsErased(const ObjectRuntime::ClassInfo&, PlayComponentRef*,
                                                 std::size_t) const;
    template <class T>
    PlayComponentLookup<T> ComponentLookup(PlayComponentRef ref, std::string_view key,
                                           bool byKey) const {
        static_assert(std::is_base_of<PlayComponent, T>::value, "Find requires PlayComponent.");
        static_assert(std::is_same<typename T::JetDeclaredClass, T>::value,
                      "Type needs its own JET_OBJECT_BODY.");
        Detail::PlayComponentBorrowAccess access;
        auto inspected = FindComponentErased(ref, key, byKey, T::StaticClass(), access);
        PlayComponentLookup<T> result;
        result.result = std::move(inspected.result);
        result.component = inspected.component;
        result.state = inspected.state;
        if (result.result && result.state == PlayReferenceState::Ready)
            result.borrow = PlayComponentBorrow<T>(std::move(access));
        return result;
    }
    bool AcceptAdmission(ObjectRuntime::ObjectAdmissionMode,
                         ObjectRuntime::ObjectId) const noexcept final;
    bool AcceptDestroyRequest() noexcept final;
    Detail::PlayWorldState* owner_ = nullptr;
    std::uint32_t record_ = UINT32_MAX;
    ObjectRuntime::ObjectId candidate_{};
    bool nativeReleaseReady_ = false;
    Math::Transform finalTransform_ = Math::Transform::Identity();
    PlayVisualStatus finalVisual_{};
    PlayEndReason ending_ = PlayEndReason::None;
};
} // namespace JetEngine::GameFramework
