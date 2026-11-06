#pragma once
#include "ClassInfo.h"
#include "PlayWorld.h"
#include "PlayLevelManager.h"
#include "PlayInput.h"

namespace JetEngine::GameFramework {
namespace Detail { class PlayDispatcher; }
class PlayObject : public ObjectRuntime::Object {
    JET_OBJECT_BODY(PlayObject,ObjectRuntime::Object)
public:
    ~PlayObject() override=default; // native destruction never dispatches lifecycle
    PlayWorld GetWorld() const noexcept;
    PlayLevel GetLevel()const noexcept;
    PlayLevelManager GetLevelManager()const noexcept;
    PlayRequestResult RequestDestroy();
    Core::RuntimeResult SetUpdateEnabled(bool);
    Core::RuntimeResult SetVisible(bool);
    Core::RuntimeResult GetTransform(Math::Transform& out) const;
    Core::RuntimeResult SetTransform(const Math::Transform&);
    Core::RuntimeResult SetVisual(PlayVisual);
    Core::RuntimeResult ClearVisual();
    Core::RuntimeResult GetVisualStatus(PlayVisualStatus& out) const;
    PlayInputView Input() const noexcept;
    PlayEndReason EndingReason() const noexcept { return ending_; }
protected:
    PlayObject()=default;
    virtual Core::RuntimeResult OnPrepare() { return Core::RuntimeResult::Success(); }
    virtual Core::RuntimeResult OnStart() { return Core::RuntimeResult::Success(); }
    virtual Core::RuntimeResult OnUpdate(float) { return Core::RuntimeResult::Success(); }
    virtual Core::RuntimeResult OnStop(PlayEndReason) { return Core::RuntimeResult::Success(); }
    virtual Core::RuntimeResult OnRelease() { return Core::RuntimeResult::Success(); }
private:
    friend class Detail::PlayWorldState;
    friend class Detail::PlayDispatcher;
    friend class Detail::PlaySessionAdapter;
    bool AcceptAdmission(ObjectRuntime::ObjectAdmissionMode,ObjectRuntime::ObjectId) const noexcept final;
    bool AcceptDestroyRequest() noexcept final;
    Detail::PlayWorldState* owner_=nullptr;
    std::uint32_t record_=UINT32_MAX;
    ObjectRuntime::ObjectId candidate_{};
    bool nativeReleaseReady_=false;
    Math::Transform finalTransform_=Math::Transform::identity();
    PlayVisualStatus finalVisual_{};
    PlayEndReason ending_=PlayEndReason::None;
};
} // namespace JetEngine::GameFramework
