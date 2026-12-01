#include "PlayObject.h"
#include "PlayInternalAccess.h"
#include "PlayAdmission.h"
#include "PlayDispatcher.h"
#include "EntityTransform.h"
#include "SceneComponent.h"
#include <cmath>
namespace JetEngine::GameFramework {
bool PlayObject::AcceptAdmission(ObjectRuntime::ObjectAdmissionMode mode,
                                 ObjectRuntime::ObjectId candidate) const noexcept {
    return mode == ObjectRuntime::ObjectAdmissionMode::Owned && owner_ &&
           owner_->AdmissionAllowed(*this, candidate);
}
bool PlayObject::AcceptDestroyRequest() noexcept {
    return nativeReleaseReady_ || (owner_ && owner_->AcceptDestroy(*this));
}

bool Detail::PlayAdmission::ValidPlacement(const Math::Transform& local) noexcept {
    const float fields[] = {
        static_cast<float>(local.translation.x), static_cast<float>(local.translation.y),
        static_cast<float>(local.translation.z), static_cast<float>(local.scale.x),
        static_cast<float>(local.scale.y),       static_cast<float>(local.scale.z),
        static_cast<float>(local.rotation.x),    static_cast<float>(local.rotation.y),
        static_cast<float>(local.rotation.z),    static_cast<float>(local.rotation.w)};
    for (float field : fields)
        if (!std::isfinite(field))
            return false;
    double norm = 0;
    for (int i = 6; i < 10; ++i)
        norm += static_cast<double>(fields[i]) * fields[i];
    if (std::fabs(norm - 1.0) > 0.0001)
        return false;
    auto matrix = World::ToWorldMatrix(local);
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (!std::isfinite(static_cast<float>(matrix.Elem(c, r))))
                return false;
    return true;
}
bool Detail::PlayAdmission::Bind(ObjectRuntime::Object& object, ObjectRuntime::ObjectId candidate,
                                 void* state) noexcept {
    auto& binding = *static_cast<AdmissionBinding*>(state);
    return binding.world->BindCandidate(object, candidate, binding.record);
}
bool Detail::PlayWorldState::BindCandidate(ObjectRuntime::Object& object,
                                           ObjectRuntime::ObjectId candidate,
                                           std::uint32_t index) noexcept {
    if (!arena_.OnOwnerThread() || index >= limits_.maxObjects)
        return false;
    auto* slot = arena_.OwnedSlot(key_);
    if (!slot || slot->stage != Stage::NativeConstruction || candidate.domain != key_.domain)
        return false;
    auto& record = records_[index];
    if (!record.occupied || record.object || record.type != &object.GetClass() ||
        record.type->size != record.bytes || object.Id().IsValid())
        return false;
    StageOverride binding(arena_, key_, Stage::NativeBinding);
    auto& play = static_cast<PlayObject&>(object);
    record.id = candidate;
    record.object = &play;
    PlayInternalAccess::Owner(play) = this;
    PlayInternalAccess::RecordIndex(play) = index;
    PlayInternalAccess::Candidate(play) = candidate;
    PlayInternalAccess::NativeReleaseReady(play) = false;
    PlayInternalAccess::FinalTransform(play) = record.transform;
    PlayInternalAccess::Ending(play) = PlayEndReason::None;
    return true;
}
bool Detail::PlayWorldState::AdmissionAllowed(const PlayObject& object,
                                              ObjectRuntime::ObjectId candidate) const noexcept {
    if (!arena_.OnOwnerThread())
        return false;
    auto* slot = arena_.OwnedSlot(key_);
    if (!slot || slot->provider != this ||
        (slot->stage != Stage::NativeConstruction && slot->stage != Stage::NativeBinding) ||
        PlayInternalAccess::RecordIndex(object) >= limits_.maxObjects || candidate.domain != key_.domain ||
        PlayInternalAccess::Candidate(object) != candidate)
        return false;
    const auto& record = records_[PlayInternalAccess::RecordIndex(object)];
    return record.occupied && record.object == &object && record.id == candidate &&
           record.type == &object.GetClass() && !object.Id().IsValid();
}
PlayObjectRef Detail::PlayWorldState::Reference(const Record& record) const noexcept {
    PlayObjectRef ref;
    ref.object_ = record.id;
    ref.world_ = key_.world;
    ref.worldGeneration_ = key_.worldGeneration;
    ref.levelIndex_ = record.level.index;
    ref.levelGeneration_ = record.level.generation;
    return ref;
}
PlayCreateResult Detail::PlayWorldState::Create(const ObjectRuntime::ClassInfo& info,
                                                std::size_t bytes, const PlaySpawnDesc& desc,
                                                Factory factory, void* state, World::LevelId level,
                                                Factory rootFactory, bool allowDefaultModelOwner) {
    using Code = Core::RuntimeResultCode;
    auto failure = [](Code code) {
        return PlayCreateResult{PlayAccessArena::Result(code, "Play.Create")};
    };
    if (!native_)
        return failure(Code::InvalidTransition);
    if (!level.IsValid())
        level = native_->PersistentLevel();
    if (!native_->CanAdmitToLevel(level))
        return failure(Code::Cancelled);
    if (!factory || bytes != info.size || !PlayAdmission::ValidPlacement(desc.transform))
        return failure(Code::InvalidArgument);
    if (!ObjectRuntime::ClassDescendsFrom(&info, PlayObject::StaticClass()))
        return failure(Code::InvalidArgument);
    if (allowDefaultModelOwner && (desc.visual.mesh.IsValid() || desc.visual.material.IsValid()))
        return failure(Code::InvalidArgument);
    bool registered = false;
    for (std::uint32_t i = 0; i < typeCount_; ++i)
        if (types_[i] == &info) {
            registered = true;
            break;
        }
    if (!registered && !allowDefaultModelOwner)
        return failure(Code::NotFound);
    auto visual = NotifyDomainOwnerValidateVisual(desc.visual);
    if (!visual)
        return {visual};
    visual = NotifyDomainOwnerReserveVisual(desc.visual, false);
    if (!visual)
        return {visual};
    auto* slot = arena_.OwnedSlot(key_);
    if (!slot)
        return failure(Code::Cancelled);
    const auto stage = slot->stage == Stage::Visitor ? slot->baseStage : slot->stage;
    const std::uint64_t delay = stage == Stage::LevelSetup ? 0 : candidate_.IsValid() ? 2 : 1;
    if (orderCount_ >= limits_.maxObjects || pendingCount_ >= limits_.maxPendingPreparations ||
        bytes > limits_.maxObjectBytes || sizeof(SceneComponent) > limits_.maxObjectBytes ||
        bytes > limits_.nativeObjectBytes ||
        sizeof(SceneComponent) > limits_.nativeObjectBytes - bytes ||
        reservedModelBytes_ > limits_.nativeObjectBytes - bytes - sizeof(SceneComponent) ||
        nativeBytes_ >
            limits_.nativeObjectBytes - bytes - sizeof(SceneComponent) - reservedModelBytes_ ||
        !limits_.maxComponentsPerOwner || reservedModelComponents_ >= limits_.maxComponents ||
        components_.orderCount_ >= limits_.maxComponents - reservedModelComponents_ ||
        nextSequence_ >= limits_.maxCreationSequence ||
        limits_.maxCreationSequence - nextSequence_ < 2 ||
        boundary_ >= limits_.maxBoundarySequence || delay > limits_.maxBoundarySequence - boundary_)
        return failure(Code::CapacityExceeded);
    std::uint32_t index = 0;
    while (index < limits_.maxObjects && records_[index].occupied)
        ++index;
    if (index == limits_.maxObjects)
        return failure(Code::CapacityExceeded);
    auto& record = records_[index];
    record = {};
    record.occupied = true;
    record.pendingPreparation = true;
    record.level = level;
    record.type = &info;
    record.bytes = bytes;
    record.transform = desc.transform;
    record.visible = desc.visible;
    record.update = desc.updateEnabled;
    record.desiredUpdate = desc.updateEnabled;
    record.visual = desc.visual;
    record.due = boundary_ + delay;
    record.sequence = nextSequence_++;
    ++pendingCount_;
    nativeBytes_ += bytes;
    // Backing entity initialization happens before entering Prepare, so failed
    // native admission has no partially admitted simulation entity to unwind.
    StageOverride construction(arena_, key_, Stage::NativeConstruction);
    AdmissionBinding binding{this, index};
    ObjectRuntime::ObjectId id{};
    auto result = objects_->CreateInitialized(factory, state, &PlayAdmission::Bind, &binding, id);
    if (!result) {
        nativeBytes_ -= bytes;
        --pendingCount_;
        record = {};
        return {result};
    }
    record.id = id;
    order_[orderCount_++] = index;
    (void)NotifyDomainOwnerReserveVisual(desc.visual, true);
    // The native binder has returned. Root admission is a second, sequential
    // transaction; neither constructor can enter gameplay or recurse admission.
    ComponentSpawnDesc rootDesc;
    auto root = CreateComponent(
        Reference(record), SceneComponent::StaticClass(), sizeof(SceneComponent), rootDesc,
        rootFactory ? rootFactory : +[](void*) -> Core::Owned<ObjectRuntime::Object> {
            return Core::Owned<ObjectRuntime::Object>(new SceneComponent);
        },
        nullptr, true);
    if (!root) {
        // Keep the provisional owner and its native charge until safe reap.
        // It was never exposed to the caller and has entered no author hook.
        PlayDispatcher::End(*this, record, PlayEndReason::StartupFailed);
        return {root.result};
    }
    record.visualStatus.state =
        desc.visual.mesh.IsValid() ? PlayVisualState::NotRequested : PlayVisualState::None;
    return {Core::RuntimeResult::Success(), Reference(record)};
}
PlayCreateResult Detail::PlayWorldState::CreateNamed(std::string_view name,
                                                     const PlaySpawnDesc& desc,
                                                     World::LevelId level) {
    const ObjectRuntime::ClassInfo* info = nullptr;
    for (std::uint32_t i = 0; i < typeCount_; ++i)
        if (name == types_[i]->name) {
            info = types_[i];
            break;
        }
    if (!info)
        return {PlayAccessArena::Result(Core::RuntimeResultCode::NotFound, "Play.CreateByName")};
    if (!info->create)
        return {
            PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument, "Play.CreateByName")};
    return Create(
        *info, info->size, desc,
        +[](void* state) -> Core::Owned<ObjectRuntime::Object> {
            return Core::Owned<ObjectRuntime::Object>(
                static_cast<const ObjectRuntime::ClassInfo*>(state)->create());
        },
        const_cast<ObjectRuntime::ClassInfo*>(info), level);
}
bool Detail::PlayWorldState::ReserveCommand(std::uint32_t index) noexcept {
    auto& record = records_[index];
    if (record.commandQueued)
        return true;
    if (!ReserveWork(commands_.get(), commandCount_, limits_.maxCommands, WorkKind::Owner, index))
        return false;
    record.commandQueued = true;
    return true;
}
bool Detail::PlayWorldState::ReserveComponentCommand(std::uint32_t index) noexcept {
    auto* record = components_.At(index);
    if (!record || !(record->flags & ComponentOccupied))
        return false;
    if (record->flags & ComponentCommandQueued)
        return true;
    if (!ReserveWork(commands_.get(), commandCount_, limits_.maxCommands, WorkKind::Component,
                     index))
        return false;
    record->flags |= ComponentCommandQueued;
    return true;
}
bool Detail::PlayWorldState::AcceptDestroy(PlayObject& object) noexcept {
    if (!arena_.OnOwnerThread())
        return false;
    if (arena_.CheckCode(ObjectKey(object), Operation::Destroy) !=
            Core::RuntimeResultCode::Success ||
        PlayInternalAccess::RecordIndex(object) >= limits_.maxObjects)
        return false;
    auto& record = records_[PlayInternalAccess::RecordIndex(object)];
    if (!record.occupied || record.object != &object || record.id != object.Id())
        return false;
    if (record.phase == RecordPhase::Ending)
        return true;
    if (record.phase == RecordPhase::Retiring || !ReserveCommand(PlayInternalAccess::RecordIndex(object)))
        return false;
    PlayDispatcher::End(*this, record, PlayEndReason::Removed);
    return true;
}
PlayRequestResult Detail::PlayWorldState::RequestDestroy(PlayObjectRef ref) {
    if (!SameScope(ref))
        return {PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument,
                                        "Play.RequestDestroy")};
    auto* record = Locate(ref);
    if (!record)
        return {PlayAccessArena::Result(Core::RuntimeResultCode::NotFound, "Play.RequestDestroy")};
    if (record->phase == RecordPhase::Ending || record->phase == RecordPhase::Retiring)
        return {Core::RuntimeResult::Success(), PlayRequestDisposition::AlreadyEnding};
    if (!record->commandQueued && commandCount_ == limits_.maxCommands)
        return {PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                        "Play.RequestDestroy")};
    if (!objects_->Destroy(record->id))
        return {PlayAccessArena::Result(Core::RuntimeResultCode::CapacityExceeded,
                                        "Play.RequestDestroy")};
    return {Core::RuntimeResult::Success(), PlayRequestDisposition::Accepted};
}
PlayRequestResult Detail::PlayWorldState::RequestSelf(PlayObject& object) {
    auto code = arena_.CheckCode(ObjectKey(object), Operation::Destroy);
    if (code != Core::RuntimeResultCode::Success)
        return {PlayAccessArena::Result(code)};
    if (PlayInternalAccess::RecordIndex(object) >= limits_.maxObjects)
        return {PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled)};
    auto& record = records_[PlayInternalAccess::RecordIndex(object)];
    if (!record.occupied || record.object != &object || record.id != object.Id())
        return {PlayAccessArena::Result(Core::RuntimeResultCode::Cancelled)};
    return RequestDestroy(Reference(record));
}
}
