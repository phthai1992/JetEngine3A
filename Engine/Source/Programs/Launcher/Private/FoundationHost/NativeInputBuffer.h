#pragma once
#include "OrderedInputAssembler.h"
#include <chrono>
#include <cmath>

namespace JetEngine::Launcher::Private {
// Owner-thread transport shared by native adapters. Baseline describes the
// START of an epoch, never the final state after the queued transitions.
class NativeInputBuffer final {
public:
    using Trace = void(*)(std::uint64_t, const DeviceInputEvent&);
    static std::uint64_t ObservationTime() noexcept {
        const auto time=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        return time>0?static_cast<std::uint64_t>(time):0;
    }
    void DiscardSourceBefore(std::uint64_t time) noexcept {if(time>sourceCutoff_)sourceCutoff_=time;}
    void SetTrace(Trace trace) noexcept { trace_=trace; }
    void Capabilities(Application::InputCapabilities value) noexcept { capabilities_=value; }
    bool Begin(bool focused, bool trustworthy=false, Application::InputButtonMask held=0,
               bool pointer=false, float x=0, float y=0) noexcept {
        if(epoch_==UINT64_MAX){closed_=true;return false;}
        ++epoch_; batch_={}; batch_.sourceEpoch=epoch_; batch_.capabilities=capabilities_;
        batch_.focused=focused; batch_.baselineTrustworthy=trustworthy;
        batch_.baselineHeld=focused?held:0; batch_.baselinePointerPresent=focused&&pointer;
        batch_.baselinePointerX=x;batch_.baselinePointerY=y;
        held_=batch_.baselineHeld;contacts_={};lastSource_=0;return !closed_;
    }
    bool IsClosed() const noexcept { return closed_; }
    bool Focused() const noexcept { return batch_.focused; }
    bool MouseButtonsDown() const noexcept {return (held_&MouseMask())!=0;}
    void DropPointerCapture() noexcept {Begin(batch_.focused,true,held_&~MouseMask());}
    bool Lost() const noexcept { return batch_.lost; }
    std::uint64_t LastSequence() const noexcept { return sequence_; }
    std::uint64_t LossCount() const noexcept { return losses_; }
    void Lose() noexcept {
        batch_.count=0;batch_.lost=true;held_=0;contacts_={};
        if(losses_==UINT64_MAX)closed_=true;else ++losses_;
    }
    void Button(Application::InputButton button,bool down,std::uint64_t time=0) noexcept {
        const auto mask=Application::ToInputButtonMask(button);
        if(!mask || !CanCollect(time) || ((held_&mask)!=0)==down)return;
        if(down)held_|=mask;else held_&=~mask;
        DeviceInputEvent event{};event.kind=down?Application::InputEventKind::ButtonDown:Application::InputEventKind::ButtonUp;
        event.button=button;Push(event,time);
    }
    void Pointer(float x,float y,std::uint64_t time=0) noexcept {
        DeviceInputEvent event{};event.kind=Application::InputEventKind::PointerMove;event.x=x;event.y=y;Push(event,time);
    }
    void Wheel(float delta,std::uint64_t time=0) noexcept {
        DeviceInputEvent event{};event.kind=Application::InputEventKind::Wheel;event.scrollDelta=delta;Push(event,time);
    }
    void Contact(Application::InputEventKind kind,std::int32_t nativeId,float x,float y,std::uint64_t time) noexcept {
        if(!CanCollect(time))return;
        ContactSlot* found=nullptr;ContactSlot* empty=nullptr;
        for(auto& slot:contacts_){if(slot.active&&slot.native==nativeId)found=&slot;if(!slot.active&&!empty)empty=&slot;}
        if(kind==Application::InputEventKind::ContactDown){
            if(found||!empty||activation_==UINT64_MAX){if(activation_==UINT64_MAX)closed_=true;Lose();return;}
            *empty={nativeId,++activation_,x,y,true};found=empty;
        }
        if(!found)return; // An unknown Move never creates a contact after focus loss.
        DeviceInputEvent event{};event.kind=kind;event.contactKey=found->key;event.x=x;event.y=y;
        found->x=x;found->y=y;
        if(kind==Application::InputEventKind::ContactUp||kind==Application::InputEventKind::ContactCancel)found->active=false;
        Push(event,time);
    }
    void CancelContacts(std::uint64_t time) noexcept {
        for(auto& slot:contacts_)if(slot.active)Contact(Application::InputEventKind::ContactCancel,slot.native,slot.x,slot.y,time);
    }
    DeviceEventBatch Drain() noexcept {
        auto result=batch_;batch_.count=0;
        if(closed_){result.focused=false;result.lost=true;}
        return result;
    }
private:
    static constexpr Application::InputButtonMask MouseMask() noexcept {
        return Application::ToInputButtonMask(Application::InputButton::MouseLeft)|Application::ToInputButtonMask(Application::InputButton::MouseRight)|Application::ToInputButtonMask(Application::InputButton::MouseMiddle);
    }
    struct ContactSlot final {std::int32_t native=0;std::uint64_t key=0;float x=0,y=0;bool active=false;};
    bool CanCollect(std::uint64_t source=0) const noexcept {return !closed_&&!batch_.lost&&batch_.focused&&(!sourceCutoff_||source>=sourceCutoff_);}
    void Push(DeviceInputEvent event,std::uint64_t source) noexcept {
        if(!CanCollect(source))return;
        if(batch_.count==batch_.values.size() || sequence_==UINT64_MAX ||
           (source && source<lastSource_) || !std::isfinite(event.x)||!std::isfinite(event.y)||!std::isfinite(event.scrollDelta)){
            if(sequence_==UINT64_MAX)closed_=true;Lose();return;
        }
        event.sequence=++sequence_;
        event.observedMicroseconds=ObservationTime();
        event.sourceMicroseconds=source;if(source)lastSource_=source;
        if(trace_)trace_(epoch_,event);
        batch_.values[batch_.count++]=event;
    }
    Application::InputCapabilities capabilities_{};
    DeviceEventBatch batch_{};
    std::array<ContactSlot,Application::kInputContactCapacity> contacts_{};
    Application::InputButtonMask held_=0;
    std::uint64_t epoch_=0,sequence_=0,activation_=0,lastSource_=0,losses_=0,sourceCutoff_=0;
    bool closed_=false;Trace trace_=nullptr;
};
} // namespace JetEngine::Launcher::Private
