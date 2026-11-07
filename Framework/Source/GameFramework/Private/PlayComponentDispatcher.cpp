#include "PlayComponentDispatcher.h"
#include "PlayDispatcher.h"
#include "SceneComponent.h"
#include "EngineRuntime.h"
#include <algorithm>
namespace JetEngine::GameFramework::Detail {
std::size_t PlayComponentDispatcher::Ordered(PlayWorldState& w,Record& owner,std::array<std::uint32_t,64>& out){
    const auto* links=w.components_.Owner(static_cast<std::uint32_t>(&owner-w.records_.get()));std::size_t count=0;
    for(auto i=links->first;i!=UINT32_MAX;i=w.components_.records_[i].nextOwner)out[count++]=i;
    auto depth=[&](std::uint32_t i){unsigned d=0;auto* c=w.components_.At(i);
        while(c&&c->object&&!(c->flags&ComponentRoot)&&ObjectRuntime::ClassDescendsFrom(c->type,SceneComponent::StaticClass())&&d<64){
            c=w.LocateComponent(static_cast<SceneComponent&>(*c->object).parent_);++d;}return d;};
    std::sort(out.begin(),out.begin()+count,[&](auto a,auto b){auto da=depth(a),db=depth(b);return da==db?w.components_.records_[a].sequence<w.components_.records_[b].sequence:da<db;});return count;
}
Core::RuntimeResult PlayComponentDispatcher::Invoke(PlayWorldState& w,ComponentRecord& c,ComponentFailureStage hook,float delta){
    const auto stage=hook==ComponentFailureStage::Prepare?Stage::Prepare:hook==ComponentFailureStage::Start?Stage::Start:
        hook==ComponentFailureStage::Update?Stage::Update:hook==ComponentFailureStage::Stop?Stage::Stop:Stage::Release;
    Invocation call(w.arena_,w.key_,stage,&EngineRuntime::SessionInput(*w.engine_),stage==Stage::Stop||stage==Stage::Release);
    if(!call.Result())return call.Result();
    auto& owner=w.records_[c.owner];IssuerIdentity identity;identity.kind=IssuerKind::Component;identity.owner=owner.id;identity.component=c.id;
    identity.ownerHint=c.owner;identity.componentHint=static_cast<std::uint32_t>(&c-w.components_.records_.get());CallbackIssuer issuer(w.arena_,identity);
    LevelCeiling ceiling(w.arena_,w.key_,w.levelKeys_[owner.level.index],w.streaming_&&(!w.native_->IsLevelPublished(owner.level)||stage==Stage::Stop||stage==Stage::Release));
    Core::RuntimeResult result=Core::RuntimeResult::Success();
    try{switch(hook){
        case ComponentFailureStage::Prepare:c.flags|=ComponentPrepareEntered;result=c.object->OnPrepare();break;
        case ComponentFailureStage::Start:c.flags|=ComponentStartAttempted;result=c.object->OnStart();break;
        case ComponentFailureStage::Update:result=c.object->OnUpdate(delta);break;
        case ComponentFailureStage::Stop:c.flags|=ComponentStopAttempted;result=c.object->OnStop(c.reason);break;
        case ComponentFailureStage::Release:c.flags|=ComponentReleaseAttempted;result=c.object->OnRelease();break;
        default:break;
    }}catch(...){result=Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,"Play.Component.Hook","Component callback threw.");}
    w.RememberComponent(w.ComponentReference(identity.componentHint),hook,result);return result;
}
Core::RuntimeResult PlayComponentDispatcher::Prepare(PlayWorldState& w,Record& owner){
    std::array<std::uint32_t,64> order{};const auto count=Ordered(w,owner,order);
    for(std::size_t j=0;j<count;++j){auto& c=w.components_.records_[order[j]];
        if(c.phase!=ComponentPhase::Pending||c.due>owner.due)continue;
        if(!(c.flags&ComponentRoot)&&ObjectRuntime::ClassDescendsFrom(c.type,SceneComponent::StaticClass())){
            auto& s=static_cast<SceneComponent&>(*c.object);auto* parent=w.LocateComponent(s.parent_);
            c.entity=w.native_->CreateEntity(owner.level);
            if(!parent||!c.entity.IsValid()||!w.native_->SetParent(c.entity,parent->entity)||!w.native_->SetLocalTransform(c.entity,s.local_)){
                auto r=PlayAccessArena::Result(Core::RuntimeResultCode::GameFailure,"Play.Component.Entity");w.RememberComponent(w.ComponentReference(order[j]),ComponentFailureStage::Prepare,r);return r;}
        }
        auto result=Invoke(w,c,ComponentFailureStage::Prepare);if(!result)return result;
        if(c.phase!=ComponentPhase::Ending)c.phase=ComponentPhase::Prepared;
    }return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayComponentDispatcher::Start(PlayWorldState& w,Record& owner){
    std::array<std::uint32_t,64> order{};const auto count=Ordered(w,owner,order);
    for(std::size_t j=0;j<count;++j){auto& c=w.components_.records_[order[j]];if(c.phase!=ComponentPhase::Prepared||(c.flags&ComponentStartAttempted))continue;
        auto result=Invoke(w,c,ComponentFailureStage::Start);if(!result)return result;
        c.flags|=ComponentStarted;if(c.phase!=ComponentPhase::Ending)c.phase=ComponentPhase::Ready;
    }return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayComponentDispatcher::Update(PlayWorldState& w,Record& owner,float delta){
    const auto* links=w.components_.Owner(static_cast<std::uint32_t>(&owner-w.records_.get()));const auto last=links->last;
    for(auto i=links->first;i!=UINT32_MAX;){auto& c=w.components_.records_[i];const auto next=c.nextOwner;
        if(owner.phase!=RecordPhase::Ready)break;
        if(c.phase==ComponentPhase::Ready&&(c.flags&ComponentUpdate)&&c.sequence<=w.cohort_){
            auto r=Invoke(w,c,ComponentFailureStage::Update,delta);if(!r){
                if(r.Stage()=="Play.Dispatch.Epoch")return r;
                // Scene subtree/root failure containment is completed with US3.
                c.phase=ComponentPhase::Ending;if(c.reason==PlayEndReason::None)c.reason=PlayEndReason::UpdateFailed;
                c.object->ending_=c.reason;
            }
        }if(i==last)break;i=next;
    }return Core::RuntimeResult::Success();
}
void PlayComponentDispatcher::End(PlayWorldState& w,Record& owner,PlayEndReason reason)noexcept{
    auto* links=w.components_.Owner(static_cast<std::uint32_t>(&owner-w.records_.get()));
    for(auto i=links->first;i!=UINT32_MAX;i=w.components_.records_[i].nextOwner){auto& c=w.components_.records_[i];if(c.phase==ComponentPhase::Retiring)continue;
        c.phase=ComponentPhase::Ending;if(c.reason==PlayEndReason::None)c.reason=reason;if(c.object)c.object->ending_=c.reason;
    }
}
Core::RuntimeResult PlayComponentDispatcher::Stop(PlayWorldState& w,Record& owner){
    std::array<std::uint32_t,64> order{};const auto count=Ordered(w,owner,order);
    for(auto j=count;j>0;--j){auto& c=w.components_.records_[order[j-1]];
        if(c.phase==ComponentPhase::Ending&&(c.flags&ComponentStarted)&&!(c.flags&ComponentStopAttempted)){
            auto r=Invoke(w,c,ComponentFailureStage::Stop);if(!(c.flags&ComponentStopAttempted))return r;
        }
    }return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayComponentDispatcher::Release(PlayWorldState& w,Record& owner){
    std::array<std::uint32_t,64> order{};const auto count=Ordered(w,owner,order);
    for(auto j=count;j>0;--j){auto& c=w.components_.records_[order[j-1]];
        if(c.phase==ComponentPhase::Ending&&(c.flags&ComponentPrepareEntered)&&!(c.flags&ComponentReleaseAttempted)){
            auto r=Invoke(w,c,ComponentFailureStage::Release);if(!(c.flags&ComponentReleaseAttempted))return r;
        }
    }return Core::RuntimeResult::Success();
}
}
