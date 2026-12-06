#include "CameraDomain.h"

#include "PlayInternalAccess.h"
#include "PlaySessionAdapter.h"
#include "PlayWorldState.h"
#include "ViewMatrices.h"
#include "World.h"

#include <cmath>

namespace JetEngine::GameFramework::Detail {

const ObjectRuntime::ClassInfo* CameraDomain::HandledClass() const noexcept {
    return &CameraComponent::StaticClass();
}

void CameraDomain::BindWorld(const DomainBindContext& context) noexcept {
    worldState_ = context.worldState;
    nativeWorld_ = context.nativeWorld;
    viewpoint_ = {};
    camera_ = {};
}

void CameraDomain::UnbindWorld() noexcept {
    viewpoint_ = {};
    camera_ = {};
    worldState_ = nullptr;
    nativeWorld_ = nullptr;
}

Core::RuntimeResult CameraDomain::OnComponentPrepare(ComponentRecord& record) {
    if (!record.object) {
        return Core::RuntimeResult::Success();
    }
    return CheckPerspective(static_cast<CameraComponent&>(*record.object).settings_);
}

void CameraDomain::OnComponentEnd(ComponentRecord& record) noexcept {
    if (camera_.Object() == record.id) {
        camera_ = {};
    }
}

Core::RuntimeResult CameraDomain::OnOwnerTransformChanging(std::uint32_t ownerIndex,
                                                           const Math::Transform& local) const {
    if (!worldState_ || ownerIndex >= worldState_->limits_.maxObjects) {
        return Core::RuntimeResult::Success();
    }
    const auto& record = worldState_->records_[ownerIndex];
    if (viewpoint_.object == worldState_->Reference(record)) {
        auto view = Math::Mat4::Identity();
        auto inverse = RenderCore::TryMakeViewFromWorld(World::ToWorldMatrix(local), view);
        if (!inverse) {
            return inverse;
        }
    }
    return Core::RuntimeResult::Success();
}

void CameraDomain::OnOwnerDetaching(std::uint32_t ownerIndex) noexcept {
    if (!worldState_ || ownerIndex >= worldState_->limits_.maxObjects) {
        return;
    }
    const auto& record = worldState_->records_[ownerIndex];
    if (viewpoint_.object == worldState_->Reference(record)) {
        viewpoint_ = {};
    }
}

void CameraDomain::OnLevelClosing(World::LevelId level) noexcept {
    if (!worldState_) {
        return;
    }
    if (viewpoint_.object.IsValid()) {
        const auto* record = worldState_->Locate(viewpoint_.object);
        if (record && record->level == level) {
            viewpoint_ = {};
        }
    }
    if (camera_.IsValid()) {
        const auto* owner = worldState_->Locate(camera_.Owner());
        if (owner && owner->level == level) {
            camera_ = {};
        }
    }
}

Core::RuntimeResult CameraDomain::CheckPerspective(const CameraSettings& value) const {
    if (!std::isfinite(value.verticalFovRadians) || !std::isfinite(value.nearPlane) ||
        !std::isfinite(value.farPlane) || !std::isfinite(value.exposureEv100) ||
        value.verticalFovRadians <= 0 || value.verticalFovRadians >= 3.14159265358979323846 ||
        value.nearPlane <= 0 || value.farPlane <= value.nearPlane) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Camera.Lens");
    }
    auto projection = Math::Mat4::Identity();
    return RenderCore::TryMakePerspective(value.verticalFovRadians, 1, value.nearPlane,
                                          value.farPlane, projection);
}

Core::RuntimeResult CameraDomain::SelectViewpoint(PlayViewpoint value) {
    if (!worldState_ || !worldState_->SameScope(value.object)) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.Viewpoint");
    }
    auto* record = worldState_->Locate(value.object);
    if (!record || record->phase == RecordPhase::Ending || record->phase == RecordPhase::Retiring) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound, "Play.Viewpoint");
    }
    auto projection = Math::Mat4::Identity(), view = Math::Mat4::Identity();
    auto result = RenderCore::TryMakePerspective(value.verticalFovRadians, 1, value.nearPlane,
                                                 value.farPlane, projection);
    if (!result) {
        return result;
    }
    result = RenderCore::TryMakeViewFromWorld(World::ToWorldMatrix(record->transform), view);
    if (!result) {
        return result;
    }
    viewpoint_ = value;
    camera_ = {};
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult CameraDomain::SelectCamera(PlayComponentRef ref) {
    if (!worldState_ || !nativeWorld_ || !worldState_->SameScope(ref.Owner())) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Camera.Selection");
    }
    auto* c = worldState_->LocateComponent(ref);
    auto* owner = worldState_->Locate(ref.Owner());
    if (!c || !owner || !c->object ||
        !ObjectRuntime::ClassDescendsFrom(c->type, CameraComponent::StaticClass())) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Camera.Selection");
    }
    if (c->phase != ComponentPhase::Ready || owner->phase != RecordPhase::Ready ||
        !nativeWorld_->IsLevelPublished(owner->level)) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Camera.Selection");
    }
    auto& camera = static_cast<CameraComponent&>(*c->object);
    auto result = CheckPerspective(camera.settings_);
    if (!result) {
        return result;
    }
    auto world = Math::Mat4::Identity(), view = Math::Mat4::Identity();
    result = worldState_->ReadSceneWorld(camera, world);
    if (result) {
        result = RenderCore::TryMakeViewFromWorld(world, view);
    }
    if (!result) {
        return result;
    }
    camera_ = ref;
    viewpoint_ = {};
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult CameraDomain::StageStartupCamera(PlayComponentRef ref) {
    if (!worldState_ || !worldState_->arena_.OnOwnerThread()) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    }
    if (!worldState_->streaming_ || worldState_->ready_ || worldState_->candidate_.IsValid() ||
        !worldState_->adapter_ || !nativeWorld_ || !worldState_->SameScope(ref.Owner())) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition,
                                       "Play.Camera.Startup");
    }
    auto* c = worldState_->LocateComponent(ref);
    auto* owner = worldState_->Locate(ref.Owner());
    const bool main = owner && worldState_->adapter_->IsMainOpeningLevel(owner->level);
    if (!main || !c || !c->object || c->phase != ComponentPhase::Ready ||
        owner->phase != RecordPhase::Ready || !nativeWorld_->IsLevelOpen(owner->level) ||
        !ObjectRuntime::ClassDescendsFrom(c->type, CameraComponent::StaticClass())) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                       "Play.Camera.Startup");
    }
    const auto& camera = static_cast<const CameraComponent&>(*c->object);
    auto result = CheckPerspective(camera.settings_);
    if (!result) {
        return result;
    }
    auto world = Math::Mat4::Identity(), view = Math::Mat4::Identity();
    if (!nativeWorld_->GetWorldMatrix(c->entity, world)) {
        return PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled, "Play.Camera.Startup");
    }
    result = RenderCore::TryMakeViewFromWorld(world, view);
    if (!result) {
        return result;
    }
    camera_ = ref;
    viewpoint_ = {};
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult CameraDomain::ClearViewpoint() {
    viewpoint_ = {};
    camera_ = {};
    return Core::RuntimeResult::Success();
}

EngineRuntime::ViewpointDesc CameraDomain::NativeViewpoint() const noexcept {
    if (!worldState_ || !worldState_->arena_.OnOwnerThread()) {
        return {};
    }
    if (!nativeWorld_ || worldState_->closing_) {
        return {};
    }
    if (worldState_->streaming_ && !worldState_->ready_) {
        return {}; // retain the private main startup selection until publication
    }
    if (camera_.IsValid()) {
        auto* c = worldState_->LocateComponent(camera_);
        auto* owner = worldState_->Locate(camera_.Owner());
        auto world = Math::Mat4::Identity(), view = Math::Mat4::Identity();
        if (!c || !owner || c->phase != ComponentPhase::Ready ||
            owner->phase != RecordPhase::Ready || !nativeWorld_->IsLevelPublished(owner->level) ||
            !nativeWorld_->IsAlive(c->entity) || !nativeWorld_->GetWorldMatrix(c->entity, world) ||
            !RenderCore::TryMakeViewFromWorld(world, view)) {
            camera_ = {};
            return {};
        }
        const auto& lens = static_cast<const CameraComponent&>(*c->object).settings_;
        return {c->entity, lens.verticalFovRadians, lens.nearPlane, lens.farPlane,
                lens.exposureEv100};
    }
    if (!viewpoint_.object.IsValid()) {
        return {};
    }
    auto* record = worldState_->Locate(viewpoint_.object);
    if (!record || record->phase != RecordPhase::Ready || !nativeWorld_->IsAlive(record->entity) ||
        (worldState_->streaming_ && !nativeWorld_->IsLevelPublished(record->level))) {
        return {};
    }
    return {record->entity, viewpoint_.verticalFovRadians, viewpoint_.nearPlane,
            viewpoint_.farPlane};
}

} // namespace JetEngine::GameFramework::Detail

namespace JetEngine::GameFramework {

Core::RuntimeResult PlayWorld::SetViewpoint(PlayViewpoint value) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = Detail::PlayWorldState::ResolveKey(Detail::PlayInternalAccess::Key(*this),
                                                     Detail::Operation::Mutate, result);
    if (!world) {
        return result;
    }
    auto* domain = world->Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot);
    return domain ? domain->SelectViewpoint(value)
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}

Core::RuntimeResult PlayWorld::ClearViewpoint() const {
    auto result = Core::RuntimeResult::Success();
    auto* world = Detail::PlayWorldState::ResolveKey(Detail::PlayInternalAccess::Key(*this),
                                                     Detail::Operation::Mutate, result);
    if (!world) {
        return result;
    }
    auto* domain = world->Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot);
    return domain ? domain->ClearViewpoint()
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}

Core::RuntimeResult PlayWorld::SetCamera(PlayComponentRef ref) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = Detail::PlayWorldState::ResolveKey(Detail::PlayInternalAccess::Key(*this),
                                                     Detail::Operation::Mutate, result);
    if (!world) {
        return result;
    }
    auto* domain = world->Domain<Detail::CameraDomain>(Detail::kCameraDomainSlot);
    return domain ? domain->SelectCamera(ref)
                  : Detail::PlayAccessArena::Result(Core::RuntimeResultCode::InvalidTransition);
}

Core::RuntimeResult PlayWorld::SetActiveCamera(PlayComponentRef cameraComp) const {
    return SetCamera(cameraComp);
}

Core::RuntimeResult PlayWorld::SetActiveCamera(PlayObjectRef cameraOwner) const {
    auto result = Core::RuntimeResult::Success();
    auto* world = Detail::PlayWorldState::ResolveKey(Detail::PlayInternalAccess::Key(*this),
                                                     Detail::Operation::Mutate, result);
    if (!world) {
        return result;
    }
    if (!cameraOwner.IsValid()) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Play.Camera", "Camera owner reference is invalid.");
    }
    PlayComponentRef refs[16]{};
    auto listed = world->ListComponents(cameraOwner, CameraComponent::StaticClass(), refs, 16);
    if (!listed) {
        return listed.result;
    }
    for (std::size_t i = 0; i < listed.written; ++i) {
        auto inspected =
            world->InspectComponent(cameraOwner, refs[i], &CameraComponent::StaticClass());
        if (inspected && inspected.state == PlayReferenceState::Ready) {
            return SetCamera(refs[i]);
        }
    }
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "Play.Camera",
                                        "Camera owner has no ready CameraComponent.");
}

Core::RuntimeResult PlayWorld::ClearCamera() const {
    return ClearViewpoint();
}

} // namespace JetEngine::GameFramework
