#include "PlayGame.h"
#include "WorldTypeRegistry.h"
#include <cstdio>
#include <cstring>
namespace JetEngine::ContentValidation {
namespace {
// Game-owned state outlives the Player; the Player borrows it only in hooks.
struct PlayerState {GameFramework::PlayObjectRef player{};std::uint64_t ticks=0,score=0;bool resourceProbe=false;std::uint64_t surface=0,device=0;};
class StreamingPlayer final:public GameFramework::PlayObject {
    JET_OBJECT_BODY(StreamingPlayer,GameFramework::PlayObject)
public:StreamingPlayer(PlayerState& state,GameFramework::PlayGame& game):state_(state),game_(game){}
private:
    Core::RuntimeResult OnUpdate(float)override{
        ++state_.ticks;state_.score+=7;
        if(state_.resourceProbe){GameFramework::PlayVisualStatus visual;auto observed=GetVisualStatus(visual);if(!observed)return observed;if(visual.state==GameFramework::PlayVisualState::Ready&&(visual.surfaceGeneration!=state_.surface||visual.deviceEpoch!=state_.device)){state_.surface=visual.surfaceGeneration;state_.device=visual.deviceEpoch;std::array<char,160> text{};auto id=Id();std::snprintf(text.data(),text.size(),"state=Ready;surface=%llu;device=%llu;common=%llu:%u:%u",(unsigned long long)state_.surface,(unsigned long long)state_.device,(unsigned long long)id.domain,id.index,id.generation);(void)game_.RecordDiagnostic("ContentValidation.ProbeSurface",text.data());}}
        Application::InputSnapshot input;auto r=Input().ReadSnapshot(input);if(!r)return r;
        auto world=GetWorld();const char* action=nullptr;
        if(input.WasPressed(Application::InputButton::W)){r=world.PreloadLevel("room_b").result;action="preload_b";}
        if(input.WasPressed(Application::InputButton::S)){r=world.UnloadLevel("room_b").result;action="discard_b";}
        if(input.WasPressed(Application::InputButton::A)||input.WasPressed(Application::InputButton::D)){
            GameFramework::PlayLevel room;r=world.GetLevel("room_b",room);const bool show=input.WasPressed(Application::InputButton::D);
            if(r)r=room.SetVisible(show);action=show?"show_b":"hide_b";
        }
        if(input.WasPressed(Application::InputButton::Space)){auto request=world.LoadLevel("room_b");r=request.result;action="load_b";}
        if(input.WasPressed(Application::InputButton::Down)){
            GameFramework::PlayLevel room;r=world.GetLevel("room_a",room);if(r){auto child=room.Create<SceneFramework::SceneObject>({});r=child.result;}
            if(r)r=world.UnloadLevel("room_a").result;action="unload_a";
        }
        if(input.WasPressed(Application::InputButton::Up)){r=world.LoadLevel("room_a").result;action="reload_a";}
        if(input.WasPressed(Application::InputButton::Left)){
            GameFramework::PlayLevel room;r=world.GetLevel("room_b",room);
            if(r){auto camera=room.Create<SceneFramework::SceneObject>({});r=camera.result;if(r)r=world.SetViewpoint({camera.object});}action="view_b";
        }
        if(input.WasPressed(Application::InputButton::Right)){r=world.UnloadLevel("room_b").result;action="unload_b";}
        if(action){std::array<char,192> message{};auto id=Id();std::snprintf(message.data(),message.size(),"action=%s;player=%llu:%u:%u;ticks=%llu;score=%llu;code=%u",action,(unsigned long long)id.domain,id.index,id.generation,(unsigned long long)state_.ticks,(unsigned long long)state_.score,unsigned(r.Code()));(void)game_.RecordDiagnostic("ContentValidation.Additive",message.data());}
        // Rejected interactive requests are observations, not fatal game frames.
        return Core::RuntimeResult::Success();
    }
    PlayerState& state_;GameFramework::PlayGame& game_;
};
JET_OBJECT_IMPL_NO_FACTORY(StreamingPlayer,GameFramework::PlayObject)
class SavedGame final:public GameFramework::PlayGame {
public:explicit SavedGame(bool probe=false):probe_(probe){player_.resourceProbe=probe;}
private:
    Core::RuntimeResult OnConfigure(GameFramework::PlayTypeRegistry& types)override{return types.Register<StreamingPlayer>();}
    Core::RuntimeResult OnLevelInstanceSetup(GameFramework::PlayLevel level,const GameFramework::PlayLevelInstanceInfo& info)override{
        if(!level.IsOpen()||!info.instance.IsValid())return SceneFramework::DocumentError("ContentValidation Level scope");
        if(probe_){auto r=level.AvailableVisuals(choices_);if(!r)return r;if(choices_.meshCount!=9||choices_.materialCount!=9)return SceneFramework::DocumentError("Probe requires the packaged 9 by 9 resource set");}
        if(std::strcmp(info.key.data(),"persistent")==0){GameFramework::PlaySpawnDesc spawn;spawn.updateEnabled=true;if(probe_){spawn.visual={choices_.meshes[0],choices_.materials[0]};spawn.transform.translation=Math::Vec3(-1,0,3);}auto made=level.Create<StreamingPlayer>(spawn,player_,*this);if(!made)return made.result;player_.player=made.object;}
        else if(probe_){GameFramework::PlaySpawnDesc spawn;spawn.visible=true;spawn.transform.translation=Math::Vec3(1,0,3);spawn.visual={choices_.meshes[(cycle_/9)%9],choices_.materials[cycle_%9]};auto made=level.Create<SceneFramework::SceneObject>(spawn);if(!made)return made.result;probeObject_=made.object;}
        return RecordDiagnostic("ContentValidation.Saved.Setup",info.key.data());
    }
    Core::RuntimeResult OnLevelInstanceReady(GameFramework::PlayLevel,const GameFramework::PlayLevelInstanceInfo& info)override{return RecordDiagnostic("ContentValidation.Saved.Ready",info.key.data());}
    Core::RuntimeResult OnLevelInstanceClosing(GameFramework::PlayLevel,const GameFramework::PlayLevelInstanceInfo& info,GameFramework::PlayEndReason)override{return RecordDiagnostic("ContentValidation.Saved.Closing",info.key.data());}
    Core::RuntimeResult OnFrame(float)override{
        if(!probe_||finished_)return Core::RuntimeResult::Success();auto world=GetWorld();if(!world.IsOpen()){if(!preparingLogged_){GameFramework::PlayContentStatistics stats;auto r=ContentStatistics(stats);if(!r)return r;if(stats.pending){preparingLogged_=true;std::array<char,128> text{};std::snprintf(text.data(),text.size(),"event=preparing;pending=%u;plan=%llu",stats.pending,(unsigned long long)stats.planCurrent);return RecordDiagnostic("ContentValidation.ResourceProbe",text.data());}}return Core::RuntimeResult::Success();}
        if(++frames_>24000)return SceneFramework::DocumentError("Resource probe timed out",Core::RuntimeResultCode::GameFailure);
        if(phase_==0){if(cycle_==120){auto a=world.UnloadLevel("room_a"),b=world.UnloadLevel("room_b");if(!a)return a.result;if(!b)return b.result;phase_=3;return Core::RuntimeResult::Success();}
            const char* next=cycle_%2?"room_a":"room_b";auto r=world.LoadLevel(next);if(!r)return r.result;request_=r.operation;phase_=1;return Core::RuntimeResult::Success();}
        if(phase_==1){GameFramework::PlayLevelStatus status;auto r=world.RequestStatus(request_,status);if(!r)return r;if(status.state==GameFramework::PlayContentState::Failed)return SceneFramework::DocumentError("Probe activation failed",status.code);if(status.state!=GameFramework::PlayContentState::Succeeded)return Core::RuntimeResult::Success();
            auto found=world.Find<SceneFramework::SceneObject>(probeObject_);if(!found||!found.borrow)return Core::RuntimeResult::Success();GameFramework::PlayVisualStatus visual;auto used=found.borrow.Use([&](SceneFramework::SceneObject& object){return object.GetVisualStatus(visual);});if(!used)return used;if(visual.state!=GameFramework::PlayVisualState::Ready)return Core::RuntimeResult::Success();
            GameFramework::PlayContentStatistics stats;r=ContentStatistics(stats);if(!r)return r;std::array<char,192> text{};std::snprintf(text.data(),text.size(),"event=cycle;n=%u;mesh=%u;material=%u;tuples=%u;claims=%u;held=%u;submitted=%llu;completed=%llu;plan=%llu;common=%llu:%u:%u;surface=%llu;device=%llu",cycle_,(cycle_/9)%9,cycle_%9,stats.tuples,stats.claims,stats.heldPackets,(unsigned long long)stats.submitted,(unsigned long long)stats.completed,(unsigned long long)stats.planCurrent,(unsigned long long)player_.player.Object().domain,player_.player.Object().index,player_.player.Object().generation,(unsigned long long)visual.surfaceGeneration,(unsigned long long)visual.deviceEpoch);r=RecordDiagnostic("ContentValidation.ResourceProbe",text.data());if(!r)return r;
            const char* old=cycle_%2?"room_b":"room_a";auto unload=world.UnloadLevel(old);if(!unload)return unload.result;request_=unload.operation;phase_=2;return Core::RuntimeResult::Success();}
        if(phase_==2){GameFramework::PlayLevelStatus status;auto r=world.RequestStatus(request_,status);if(!r)return r;if(status.state!=GameFramework::PlayContentState::Succeeded)return Core::RuntimeResult::Success();++cycle_;phase_=0;return Core::RuntimeResult::Success();}
        GameFramework::PlayLevelStatus a,b;auto r=world.LevelStatus("room_a",a);if(r)r=world.LevelStatus("room_b",b);if(!r)return r;if(a.actual!=GameFramework::PlayLevelState::Unloaded||b.actual!=GameFramework::PlayLevelState::Unloaded)return Core::RuntimeResult::Success();r=TrimContentCache();if(!r)return r;GameFramework::PlayContentStatistics stats;r=ContentStatistics(stats);if(!r)return r;
        if(stats.tuples!=1||stats.meshes!=1||stats.materials!=1||stats.claims!=1||stats.pending||stats.gpuRetiring||stats.planCurrent)return Core::RuntimeResult::Success();
        if(world.Inspect(player_.player).state!=GameFramework::PlayReferenceState::Ready)return SceneFramework::DocumentError("Persistent survivor expired");
        std::array<char,192> text{};std::snprintf(text.data(),text.size(),"event=final;cycles=%u;tuples=%u;meshes=%u;materials=%u;textures=%u;claims=%u;scopes=%u;demands=%u;requests=%u;plan=%llu;gpu=%llu;retiring=%llu",cycle_,stats.tuples,stats.meshes,stats.materials,stats.textures,stats.claims,stats.scopes,stats.demands,stats.requests,(unsigned long long)stats.planCurrent,(unsigned long long)stats.gpuAllocated,(unsigned long long)stats.gpuRetiring);finished_=true;return RecordDiagnostic("ContentValidation.ResourceProbe",text.data());
    }
    bool probe_=false,finished_=false,preparingLogged_=false;unsigned cycle_=0,phase_=0,frames_=0;GameFramework::PlayVisualChoices choices_{};GameFramework::PlayObjectRef probeObject_{};GameFramework::PlayContentRequestId request_{};
    PlayerState player_{};
};
}
Core::Owned<GameFramework::PlayGame> CreateContentValidationLevelStreamingProbeGame(){return std::make_unique<SavedGame>(true);}
Core::Owned<GameFramework::PlayGame> CreateContentValidationLevelStreamingGame(){return std::make_unique<SavedGame>();}
}
