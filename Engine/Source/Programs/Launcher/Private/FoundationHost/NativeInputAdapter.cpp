#include "NativeInputAdapter.h"
#if defined(ANDROID)
#include <android/input.h>
#include <android/keycodes.h>
#else
#include <windowsx.h>
#pragma comment(lib,"Comctl32.lib")
#endif

namespace JetEngine::Launcher::Private {
using Button=Application::InputButton;
using Kind=Application::InputEventKind;
#if defined(ANDROID)
NativeInputAdapter* NativeInputAdapter::owner_=nullptr;
namespace {
Button PhysicalKey(std::int32_t code) noexcept {
    switch(code){
    case AKEYCODE_ESCAPE:case AKEYCODE_BACK:return Button::Escape;
    case AKEYCODE_ENTER:case AKEYCODE_NUMPAD_ENTER:return Button::Enter;
    case AKEYCODE_SPACE:return Button::Space;
    case AKEYCODE_DPAD_LEFT:return Button::Left;case AKEYCODE_DPAD_RIGHT:return Button::Right;
    case AKEYCODE_DPAD_UP:return Button::Up;case AKEYCODE_DPAD_DOWN:return Button::Down;
    case AKEYCODE_W:return Button::W;case AKEYCODE_A:return Button::A;case AKEYCODE_S:return Button::S;case AKEYCODE_D:return Button::D;
    default:return Button::Count;}
}
std::uint64_t Microseconds(std::int64_t nanos) noexcept{return nanos>0?static_cast<std::uint64_t>(nanos)/1000:0;}
}
bool NativeInputAdapter::Attach(android_app* app) noexcept {
    if(attached_)return app_==app;
    if(!app || owner_)return false;
    app_=app;previousInput_=app->onInputEvent;previousCommand_=app->onAppCmd;
    owner_=this;buffer_.Capabilities({true,true,true,true,false});
    buffer_.DiscardSourceBefore(NativeInputBuffer::ObservationTime());
    Rebaseline(true);app->onInputEvent=&Input;app->onAppCmd=&Command;attached_=true;return !buffer_.IsClosed();
}
void NativeInputAdapter::Shutdown() noexcept {
    if(!attached_)return;
    if(app_->onInputEvent==&Input)app_->onInputEvent=previousInput_;
    if(app_->onAppCmd==&Command)app_->onAppCmd=previousCommand_;
    if(owner_==this)owner_=nullptr;
    attached_=false;app_=nullptr;previousInput_=nullptr;previousCommand_=nullptr;
    buffer_.Begin(false);buffer_.SetTrace(nullptr);
}
void NativeInputAdapter::Rebaseline(bool focused) noexcept {
    if(!focused)buffer_.DiscardSourceBefore(NativeInputBuffer::ObservationTime());
    buffer_.Begin(focused);
}
std::int32_t NativeInputAdapter::Input(android_app* app,AInputEvent* event){
    auto* self=owner_;
    if(!self || self->app_!=app)return 0;
    // Copy before forwarding; the native queue owns event only for this call.
    self->Collect(event);const auto previous=self->previousInput_;
    return previous?previous(app,event):0;
}
void NativeInputAdapter::Command(android_app* app,std::int32_t command){
    auto* self=owner_;if(!self || self->app_!=app)return;
    const auto previous=self->previousCommand_; // forwarding may call Exit/Init
    switch(command){
    case APP_CMD_LOST_FOCUS:case APP_CMD_PAUSE:case APP_CMD_STOP:case APP_CMD_TERM_WINDOW:case APP_CMD_DESTROY:self->Rebaseline(false);break;
    case APP_CMD_GAINED_FOCUS:self->Rebaseline(true);break;
    case APP_CMD_WINDOW_RESIZED:case APP_CMD_CONFIG_CHANGED:
        self->buffer_.DiscardSourceBefore(NativeInputBuffer::ObservationTime());self->Rebaseline(self->buffer_.Focused());break;
    default:break;}
    if(previous)previous(app,command);
}
void NativeInputAdapter::Collect(AInputEvent* event) noexcept {
    if(AInputEvent_getType(event)==AINPUT_EVENT_TYPE_KEY){
        const auto action=AKeyEvent_getAction(event);
        if(action==AKEY_EVENT_ACTION_DOWN||action==AKEY_EVENT_ACTION_UP)
            buffer_.Button(PhysicalKey(AKeyEvent_getKeyCode(event)),action==AKEY_EVENT_ACTION_DOWN,Microseconds(AKeyEvent_getEventTime(event)));
        return;
    }
    if(AInputEvent_getType(event)!=AINPUT_EVENT_TYPE_MOTION)return;
    const auto source=AInputEvent_getSource(event);
    const auto packed=AMotionEvent_getAction(event);const auto action=packed&AMOTION_EVENT_ACTION_MASK;
    const auto count=AMotionEvent_getPointerCount(event);const auto time=Microseconds(AMotionEvent_getEventTime(event));
    if((source&AINPUT_SOURCE_TOUCHSCREEN)==AINPUT_SOURCE_TOUCHSCREEN || (source&AINPUT_SOURCE_STYLUS)==AINPUT_SOURCE_STYLUS){
        const auto index=static_cast<std::size_t>((packed&AMOTION_EVENT_ACTION_POINTER_INDEX_MASK)>>AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
        if(count>Application::kInputContactCapacity || (count && index>=count)){buffer_.Lose();return;}
        if(action==AMOTION_EVENT_ACTION_CANCEL){buffer_.CancelContacts(time);return;}
        // History is oldest first, followed by the current sample. It precedes
        // a pointer-up/down transition and uses native pointer IDs, not indices.
        for(std::size_t h=0;h<AMotionEvent_getHistorySize(event);++h)
            for(std::size_t p=0;p<count;++p)
                buffer_.Contact(Kind::ContactMove,AMotionEvent_getPointerId(event,p),AMotionEvent_getHistoricalX(event,p,h),AMotionEvent_getHistoricalY(event,p,h),Microseconds(AMotionEvent_getHistoricalEventTime(event,h)));
        if(action==AMOTION_EVENT_ACTION_MOVE){
            for(std::size_t p=0;p<count;++p)buffer_.Contact(Kind::ContactMove,AMotionEvent_getPointerId(event,p),AMotionEvent_getX(event,p),AMotionEvent_getY(event,p),time);
        }else if(count&&(action==AMOTION_EVENT_ACTION_DOWN||action==AMOTION_EVENT_ACTION_POINTER_DOWN||action==AMOTION_EVENT_ACTION_UP||action==AMOTION_EVENT_ACTION_POINTER_UP)){
            const bool down=action==AMOTION_EVENT_ACTION_DOWN||action==AMOTION_EVENT_ACTION_POINTER_DOWN;
            // Preserve final coordinates of the other contacts in this packet.
            for(std::size_t p=0;p<count;++p)if(p!=index)buffer_.Contact(Kind::ContactMove,AMotionEvent_getPointerId(event,p),AMotionEvent_getX(event,p),AMotionEvent_getY(event,p),time);
            buffer_.Contact(down?Kind::ContactDown:Kind::ContactUp,AMotionEvent_getPointerId(event,index),AMotionEvent_getX(event,index),AMotionEvent_getY(event,index),time);
        }
    }else if((source&AINPUT_SOURCE_MOUSE)==AINPUT_SOURCE_MOUSE && count){
        buffer_.Pointer(AMotionEvent_getX(event,0),AMotionEvent_getY(event,0),time);
        const auto buttons=AMotionEvent_getButtonState(event);
        buffer_.Button(Button::MouseLeft,(buttons&AMOTION_EVENT_BUTTON_PRIMARY)!=0,time);
        buffer_.Button(Button::MouseRight,(buttons&AMOTION_EVENT_BUTTON_SECONDARY)!=0,time);
        buffer_.Button(Button::MouseMiddle,(buttons&AMOTION_EVENT_BUTTON_TERTIARY)!=0,time);
        if(action==AMOTION_EVENT_ACTION_SCROLL)buffer_.Wheel(AMotionEvent_getAxisValue(event,AMOTION_EVENT_AXIS_VSCROLL,0),time);
    }
}
#else
namespace {
constexpr int keys[]={VK_ESCAPE,VK_RETURN,VK_SPACE,VK_LEFT,VK_RIGHT,VK_UP,VK_DOWN,'W','A','S','D',VK_LBUTTON,VK_RBUTTON,VK_MBUTTON};
constexpr UINT scans[]={0x01,0x1c,0x39,0xe04b,0xe04d,0xe048,0xe050,0x11,0x1e,0x1f,0x20};
static_assert(sizeof(keys)/sizeof(keys[0])==kNativeInputBindingCount);
Button PhysicalKey(UINT scan,bool extended) noexcept {
    if(extended)scan|=0xe000;
    if(scan==0xe01c)return Button::Enter;
    for(std::size_t i=0;i<sizeof(scans)/sizeof(scans[0]);++i)if(scan==scans[i])return static_cast<Button>(i);
    return Button::Count;
}
}
bool NativeInputAdapter::Attach(HWND window) noexcept {
    if(attached_)return window_==window;
    if(!window || GetWindowThreadProcessId(window,nullptr)!=GetCurrentThreadId())return false;
    window_=window;buffer_.Capabilities({true,true,false,false,true});
    if(!RegisterKeyboard()){window_=nullptr;return false;}
    Rebaseline(GetFocus()==window);
    attached_=SetWindowSubclass(window,&Message,reinterpret_cast<UINT_PTR>(this),reinterpret_cast<DWORD_PTR>(this))!=FALSE;
    if(!attached_){RemoveKeyboard();window_=nullptr;}
    return attached_&&!buffer_.IsClosed();
}
void NativeInputAdapter::Shutdown() noexcept {
    RemoveKeyboard();
    ReleasePointerCapture();
    if(attached_)RemoveWindowSubclass(window_,&Message,reinterpret_cast<UINT_PTR>(this));
    attached_=false;window_=nullptr;buffer_.Begin(false);buffer_.SetTrace(nullptr);
}
namespace {
bool KeyboardOwner(HWND& owner) noexcept {
    // A fixed list avoids allocation during collection and refuses ambiguous
    // process state rather than replacing another library's registration.
    RAWINPUTDEVICE devices[64]{};UINT count=64;
    const UINT copied=GetRegisteredRawInputDevices(devices,&count,sizeof(RAWINPUTDEVICE));
    if(copied==UINT(-1))return false;
    owner=nullptr;
    for(UINT i=0;i<copied;++i)if(devices[i].usUsagePage==1&&devices[i].usUsage==6){
        // Null also denotes an existing foreground registration, so use an
        // invalid sentinel to distinguish it from no registered collection.
        owner=devices[i].hwndTarget?devices[i].hwndTarget:reinterpret_cast<HWND>(UINT_PTR{1});return true;
    }
    return true;
}
}
bool NativeInputAdapter::RegisterKeyboard() noexcept {
    HWND owner=nullptr;if(!KeyboardOwner(owner)||owner)return false;
    RAWINPUTDEVICE keyboard{1,6,0,window_};
    keyboardRegistered_=RegisterRawInputDevices(&keyboard,1,sizeof(keyboard))!=FALSE;
    return keyboardRegistered_;
}
void NativeInputAdapter::RemoveKeyboard() noexcept {
    if(!keyboardRegistered_)return;
    HWND owner=nullptr;
    if(KeyboardOwner(owner)&&owner==window_){RAWINPUTDEVICE keyboard{1,6,RIDEV_REMOVE,nullptr};(void)RegisterRawInputDevices(&keyboard,1,sizeof(keyboard));}
    keyboardRegistered_=false;
}
void NativeInputAdapter::Rebaseline(bool focused) noexcept {
    Application::InputButtonMask held=0;POINT position{};
    const bool pointer=focused&&GetCursorPos(&position)&&ScreenToClient(window_,&position);
    if(focused)for(std::size_t i=0;i<kNativeInputBindingCount;++i){
        const UINT code=i<sizeof(scans)/sizeof(scans[0])?MapVirtualKeyExW(scans[i],MAPVK_VSC_TO_VK_EX,GetKeyboardLayout(0)):static_cast<UINT>(keys[i]);
        if(code && (GetAsyncKeyState(static_cast<int>(code))&0x8000))held|=Application::InputButtonMask{1}<<i;
    }
    buffer_.Begin(focused,true,held,pointer,static_cast<float>(position.x),static_cast<float>(position.y));
}
void NativeInputAdapter::ReleasePointerCapture() noexcept {
    if(ownsCapture_&&GetCapture()==window_){releasingCapture_=true;(void)ReleaseCapture();releasingCapture_=false;}
    ownsCapture_=false;
}
LRESULT CALLBACK NativeInputAdapter::Message(HWND window,UINT message,WPARAM wParam,LPARAM lParam,UINT_PTR id,DWORD_PTR data){
    auto* self=reinterpret_cast<NativeInputAdapter*>(data);
    switch(message){
    case WM_SETFOCUS:self->Rebaseline(true);break;
    case WM_KILLFOCUS:case WM_CANCELMODE:self->Rebaseline(false);self->ReleasePointerCapture();break;
    case WM_ACTIVATEAPP:if(!wParam)self->Rebaseline(false);break;
    case WM_CAPTURECHANGED:
        self->ownsCapture_=false;
        if(!self->releasingCapture_)self->buffer_.DropPointerCapture();
        break;
    case WM_INPUT:{
        RAWINPUTHEADER header{};UINT headerSize=sizeof(header);
        if(GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam),RID_HEADER,&header,&headerSize,sizeof(header))==UINT(-1)){self->buffer_.Lose();break;}
        if(header.dwType!=RIM_TYPEKEYBOARD)break;
        RAWINPUT raw{};UINT size=sizeof(raw);
        const UINT copied=GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam),RID_INPUT,&raw,&size,sizeof(RAWINPUTHEADER));
        if(copied==UINT(-1)){self->buffer_.Lose();break;}
        if(raw.data.keyboard.MakeCode==KEYBOARD_OVERRUN_MAKE_CODE){self->buffer_.Lose();break;}
        if(!(raw.data.keyboard.Flags&RI_KEY_E1))
            self->buffer_.Button(PhysicalKey(raw.data.keyboard.MakeCode,(raw.data.keyboard.Flags&RI_KEY_E0)!=0),(raw.data.keyboard.Flags&RI_KEY_BREAK)==0);
        break;
    }
    case WM_MOUSEMOVE:self->buffer_.Pointer(static_cast<float>(GET_X_LPARAM(lParam)),static_cast<float>(GET_Y_LPARAM(lParam)));break;
    case WM_LBUTTONDOWN:case WM_LBUTTONUP:case WM_RBUTTONDOWN:case WM_RBUTTONUP:case WM_MBUTTONDOWN:case WM_MBUTTONUP:{
        self->buffer_.Pointer(static_cast<float>(GET_X_LPARAM(lParam)),static_cast<float>(GET_Y_LPARAM(lParam)));
        const auto button=(message==WM_LBUTTONDOWN||message==WM_LBUTTONUP)?Button::MouseLeft:
            (message==WM_RBUTTONDOWN||message==WM_RBUTTONUP)?Button::MouseRight:Button::MouseMiddle;
        const bool down=message==WM_LBUTTONDOWN||message==WM_RBUTTONDOWN||message==WM_MBUTTONDOWN;
        self->buffer_.Button(button,down);
        if(down&&self->buffer_.Focused()&&!GetCapture()){(void)SetCapture(window);self->ownsCapture_=GetCapture()==window;}
        if(!down&&!self->buffer_.MouseButtonsDown())self->ReleasePointerCapture();
        break;
    }
    case WM_MOUSEWHEEL:self->buffer_.Wheel(static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam))/WHEEL_DELTA);break;
    case WM_NCDESTROY:
        self->ReleasePointerCapture();self->RemoveKeyboard();RemoveWindowSubclass(window,&Message,id);self->attached_=false;self->window_=nullptr;self->buffer_.Begin(false);break;
    default:break;
    }
    return DefSubclassProc(window,message,wParam,lParam);
}
#endif
void NativeInputAdapter::QueueRebaseline() noexcept {
#if defined(ANDROID)
    buffer_.DiscardSourceBefore(NativeInputBuffer::ObservationTime());
#endif
    if(attached_)Rebaseline(buffer_.Focused());
}
DeviceEventBatch NativeInputAdapter::Poll() noexcept {
    auto result=buffer_.Drain();
    if(!attached_){result.focused=false;result.lost=true;}
    else if(buffer_.Lost())Rebaseline(buffer_.Focused());
    return result;
}
} // namespace JetEngine::Launcher::Private
