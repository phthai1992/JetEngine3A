#pragma once
#include "PlayComponentBorrow.h"
#include "PlayWorld.h"
#include "PlayLevelManager.h"
#include "PlayInput.h"

namespace JetEngine::GameFramework {
namespace Detail { class PlayComponentDispatcher; }
// Native Object sibling of PlayObject. Constructors copy settings; destructors
// never dispatch author hooks. The owning World controls immutable binding.
class PlayComponent : public ObjectRuntime::Object {
    JET_OBJECT_BODY(PlayComponent,ObjectRuntime::Object)
public:
    ~PlayComponent()override=default;
    PlayComponentRef Reference()const noexcept;
    PlayObjectRef GetOwnerRef()const noexcept;
    ComponentKey GetKey()const;
    template<class T> PlayLookup<T> FindOwner()const;
    PlayComponentInspectResult InspectComponent(PlayComponentRef)const;
    template<class T> PlayComponentLookup<T> FindComponent(PlayComponentRef)const;
    template<class T> PlayComponentLookup<T> FindComponentByKey(std::string_view)const;
    template<class T> PlayComponentListResult FindComponents(PlayComponentRef*,std::size_t)const;
    PlayWorld GetWorld()const noexcept;
    PlayLevel GetLevel()const noexcept;
    PlayLevelManager GetLevelManager()const noexcept;
    PlayInputView Input()const noexcept;
    Core::RuntimeResult SetUpdateEnabled(bool);
    PlayRequestResult RequestRemove(ComponentRemovalPolicy=ComponentRemovalPolicy::RejectChildren);
    PlayEndReason EndingReason()const noexcept{return ending_;}
protected:
    PlayComponent()=default;
    virtual Core::RuntimeResult OnPrepare();
    virtual Core::RuntimeResult OnStart();
    virtual Core::RuntimeResult OnUpdate(float);
    virtual Core::RuntimeResult OnStop(PlayEndReason);
    virtual Core::RuntimeResult OnRelease();
private:
    friend class Detail::PlayWorldState;friend class Detail::PlayComponentState;
    friend class Detail::PlayComponentDispatcher;
    bool AcceptAdmission(ObjectRuntime::ObjectAdmissionMode,ObjectRuntime::ObjectId)const noexcept final;
    bool AcceptDestroyRequest()noexcept final;
    Detail::PlayWorldState* world_=nullptr;
    PlayObjectRef owner_{};ObjectRuntime::ObjectId candidate_{};
    std::uint32_t record_=UINT32_MAX;
    bool nativeReleaseReady_=false;PlayEndReason ending_=PlayEndReason::None;
};
}
