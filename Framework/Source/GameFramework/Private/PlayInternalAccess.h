#pragma once

#include "PlayComponent.h"
#include "PlayObject.h"
#include "PlayObjectBorrow.h"
#include "PlayWorld.h"

namespace JetEngine::GameFramework::Detail {

// Single narrow internal access bridge for GameFramework/Private translation
// units, eliminating multi-class friend spiderwebs across public headers
// (ADR-0035).
struct PlayInternalAccess final {
    // PlayWorld -----------------------------------------------------------
    static AccessKey& Key(PlayWorld& world) noexcept {
        return world.key_;
    }
    static const AccessKey& Key(const PlayWorld& world) noexcept {
        return world.key_;
    }
    static PlayWorld MakeWorld(AccessKey key) noexcept {
        PlayWorld world;
        world.key_ = key;
        return world;
    }

    // PlayBorrowAccess ----------------------------------------------------
    static AccessKey& Key(PlayBorrowAccess& access) noexcept {
        return access.key_;
    }
    static PlayObjectRef& Object(PlayBorrowAccess& access) noexcept {
        return access.object_;
    }
    static const ObjectRuntime::ClassInfo*& Requested(PlayBorrowAccess& access) noexcept {
        return access.requested_;
    }

    // PlayComponentRef ----------------------------------------------------
    static ObjectRuntime::ObjectId& Object(PlayComponentRef& ref) noexcept {
        return ref.object_;
    }
    static PlayObjectRef& Owner(PlayComponentRef& ref) noexcept {
        return ref.owner_;
    }
    static std::uint32_t& Hint(PlayComponentRef& ref) noexcept {
        return ref.hint_;
    }
    static std::uint32_t Hint(const PlayComponentRef& ref) noexcept {
        return ref.hint_;
    }
    static PlayComponentRef MakeComponentRef(ObjectRuntime::ObjectId object, PlayObjectRef owner,
                                             std::uint32_t hint) noexcept {
        PlayComponentRef ref;
        ref.object_ = object;
        ref.owner_ = owner;
        ref.hint_ = hint;
        return ref;
    }

    // PlayObject ----------------------------------------------------------
    static PlayWorldState*& Owner(PlayObject& object) noexcept {
        return object.owner_;
    }
    static PlayWorldState* Owner(const PlayObject& object) noexcept {
        return object.owner_;
    }
    static std::uint32_t& RecordIndex(PlayObject& object) noexcept {
        return object.record_;
    }
    static std::uint32_t RecordIndex(const PlayObject& object) noexcept {
        return object.record_;
    }
    static ObjectRuntime::ObjectId& Candidate(PlayObject& object) noexcept {
        return object.candidate_;
    }
    static ObjectRuntime::ObjectId Candidate(const PlayObject& object) noexcept {
        return object.candidate_;
    }
    static bool& NativeReleaseReady(PlayObject& object) noexcept {
        return object.nativeReleaseReady_;
    }
    static Math::Transform& FinalTransform(PlayObject& object) noexcept {
        return object.finalTransform_;
    }
    static const Math::Transform& FinalTransform(const PlayObject& object) noexcept {
        return object.finalTransform_;
    }
    static PlayVisualStatus& FinalVisual(PlayObject& object) noexcept {
        return object.finalVisual_;
    }
    static const PlayVisualStatus& FinalVisual(const PlayObject& object) noexcept {
        return object.finalVisual_;
    }
    static PlayEndReason& Ending(PlayObject& object) noexcept {
        return object.ending_;
    }
    static Core::RuntimeResult Compose(PlayObject& object, ComponentBuilder& builder) {
        return object.OnCompose(builder);
    }
    static Core::RuntimeResult Prepare(PlayObject& object) {
        return object.OnPrepare();
    }
    static Core::RuntimeResult Start(PlayObject& object) {
        return object.OnStart();
    }
    static Core::RuntimeResult Update(PlayObject& object, float dt) {
        return object.OnUpdate(dt);
    }
    static Core::RuntimeResult Stop(PlayObject& object, PlayEndReason reason) {
        return object.OnStop(reason);
    }
    static Core::RuntimeResult Release(PlayObject& object) {
        return object.OnRelease();
    }

    // PlayComponent -------------------------------------------------------
    static PlayWorldState*& World(PlayComponent& component) noexcept {
        return component.world_;
    }
    static PlayWorldState* World(const PlayComponent& component) noexcept {
        return component.world_;
    }
    static PlayObjectRef& Owner(PlayComponent& component) noexcept {
        return component.owner_;
    }
    static const PlayObjectRef& Owner(const PlayComponent& component) noexcept {
        return component.owner_;
    }
    static ObjectRuntime::ObjectId& Candidate(PlayComponent& component) noexcept {
        return component.candidate_;
    }
    static ObjectRuntime::ObjectId Candidate(const PlayComponent& component) noexcept {
        return component.candidate_;
    }
    static std::uint32_t& RecordIndex(PlayComponent& component) noexcept {
        return component.record_;
    }
    static std::uint32_t RecordIndex(const PlayComponent& component) noexcept {
        return component.record_;
    }
    static bool& NativeReleaseReady(PlayComponent& component) noexcept {
        return component.nativeReleaseReady_;
    }
    static PlayEndReason& Ending(PlayComponent& component) noexcept {
        return component.ending_;
    }
    static Core::RuntimeResult Prepare(PlayComponent& component) {
        return component.OnPrepare();
    }
    static Core::RuntimeResult Start(PlayComponent& component) {
        return component.OnStart();
    }
    static Core::RuntimeResult Update(PlayComponent& component, float dt) {
        return component.OnUpdate(dt);
    }
    static Core::RuntimeResult Stop(PlayComponent& component, PlayEndReason reason) {
        return component.OnStop(reason);
    }
    static Core::RuntimeResult Release(PlayComponent& component) {
        return component.OnRelease();
    }
};

} // namespace JetEngine::GameFramework::Detail
