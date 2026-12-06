#pragma once
// @je-contract: Docs/Architecture/Contracts/components.md | @je-adr: 0027, 0035, 0040
#include "PlayComponentBorrow.h"
#include "PlayWorld.h"
#include "PlayLevelManager.h"
#include "PlayInput.h"

namespace JetEngine::GameFramework {
namespace Detail {
class PlayComponentDispatcher;
}
// Native Object sibling of PlayObject. Constructors copy settings; destructors
// never dispatch author hooks. The owning World controls immutable binding.
class PlayComponent : public ObjectRuntime::Object {
    JET_OBJECT_BODY(PlayComponent, ObjectRuntime::Object)
public:
    ~PlayComponent() override = default;
    PlayComponentRef Reference() const noexcept;
    PlayObjectRef GetOwnerRef() const noexcept;
    ComponentKey GetKey() const;
    template <class T> PlayLookup<T> FindOwner() const {
        static_assert(std::is_base_of<PlayObject, T>::value, "FindOwner requires PlayObject.");
        static_assert(std::is_same<typename T::JetDeclaredClass, T>::value,
                      "Type needs its own JET_OBJECT_BODY.");
        Detail::PlayBorrowAccess access;
        auto inspected = FindOwnerErased(T::StaticClass(), access);
        PlayLookup<T> out;
        out.result = std::move(inspected.result);
        out.object = inspected.object;
        out.state = inspected.state;
        if (out.result && out.state == PlayReferenceState::Ready)
            out.borrow = PlayObjectBorrow<T>(std::move(access));
        return out;
    }
    PlayComponentInspectResult InspectComponent(PlayComponentRef) const;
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
    PlayWorld GetWorld() const noexcept;
    PlayLevel GetLevel() const noexcept;
    PlayLevelManager GetLevelManager() const noexcept;
    PlayLevelManager Levels() const noexcept {
        return GetLevelManager();
    }
    PlayInputView Input() const noexcept;
    Core::RuntimeResult SetUpdateEnabled(bool);
    PlayRequestResult
        RequestRemove(ComponentRemovalPolicy = ComponentRemovalPolicy::RejectChildren);
    PlayEndReason EndingReason() const noexcept {
        return ending_;
    }

protected:
    PlayComponent() = default;
    virtual Core::RuntimeResult OnPrepare();
    virtual Core::RuntimeResult OnStart();
    virtual Core::RuntimeResult OnUpdate(float);
    virtual Core::RuntimeResult OnStop(PlayEndReason);
    virtual Core::RuntimeResult OnRelease();

private:
    friend struct Detail::PlayInternalAccess;
    PlayInspectResult FindOwnerErased(const ObjectRuntime::ClassInfo&,
                                      Detail::PlayBorrowAccess&) const;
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
    Detail::PlayWorldState* world_ = nullptr;
    PlayObjectRef owner_{};
    ObjectRuntime::ObjectId candidate_{};
    std::uint32_t record_ = UINT32_MAX;
    bool nativeReleaseReady_ = false;
    PlayEndReason ending_ = PlayEndReason::None;
};
}
