#include "TestFramework.h"
#include "NativeInputAdapter.h"
#include "InputSampleAssembler.h"
using namespace JetEngine::Launcher::Private;
#if defined(ANDROID)
namespace {
int commands=0;android_app* seen=nullptr;
void PriorCommand(android_app* app,std::int32_t){++commands;seen=app;}
std::int32_t PriorInput(android_app*,AInputEvent*){return 7;}
}
JET_TEST("Native Android callback composition forwards once and restores prior ownership"){
    android_app app{};int token=42;app.userData=&token;app.onAppCmd=&PriorCommand;app.onInputEvent=&PriorInput;
    NativeInputAdapter adapter;commands=0;JET_CHECK(adapter.Attach(&app));
    const auto callback=app.onAppCmd;
    callback(&app,APP_CMD_LOST_FOCUS);
    JET_CHECK(commands==1&&seen==&app&&app.userData==&token&&!adapter.Poll().focused);
    callback(&app,APP_CMD_GAINED_FOCUS);
    const auto regained=adapter.Poll();JET_CHECK(commands==2&&regained.focused&&!regained.baselineTrustworthy);
    JET_CHECK(app.onInputEvent!=&PriorInput);
    adapter.Shutdown();JET_CHECK(app.onAppCmd==&PriorCommand&&app.onInputEvent==&PriorInput&&app.userData==&token);
    callback(&app,APP_CMD_GAINED_FOCUS);JET_CHECK(commands==2); // detached storage is never called
    JET_CHECK(adapter.Attach(&app));JET_CHECK(adapter.Poll().sourceEpoch>regained.sourceEpoch);
    adapter.Shutdown();
}
JET_TEST("Native Android callback teardown does not overwrite a newer owner"){
    android_app app{};app.onAppCmd=&PriorCommand;NativeInputAdapter adapter;JET_CHECK(adapter.Attach(&app));
    app.onAppCmd=nullptr;adapter.Shutdown();JET_CHECK(app.onAppCmd==nullptr);
}
#else
namespace {
int forwarded=0;
LRESULT CALLBACK PriorWindow(HWND window,UINT message,WPARAM w,LPARAM l){
    if(message==WM_KEYDOWN||message==WM_KEYUP)++forwarded;
    return DefWindowProcW(window,message,w,l);
}
struct TestWindow final {
    HWND handle=nullptr;
    TestWindow(){WNDCLASSW kind{};kind.lpfnWndProc=&PriorWindow;kind.hInstance=GetModuleHandleW(nullptr);kind.lpszClassName=L"JetEngine.NativeInput.Test";
        RegisterClassW(&kind);handle=CreateWindowW(kind.lpszClassName,L"Input callback test",WS_OVERLAPPED,0,0,10,10,nullptr,nullptr,kind.hInstance,nullptr);}
    ~TestWindow(){if(handle)DestroyWindow(handle);}
};
}
JET_TEST("Native Windows subclass forwards legacy keys without duplicate delivery and retains short mouse edges"){
    TestWindow window;JET_CHECK(window.handle!=nullptr);NativeInputAdapter adapter;JET_CHECK(adapter.Attach(window.handle));
    SendMessageW(window.handle,WM_SETFOCUS,0,0);(void)adapter.Poll();forwarded=0;
    // Keyboard delivery belongs only to raw input, never legacy text/IME keys.
    SendMessageW(window.handle,WM_KEYDOWN,0x1d,LPARAM{0x11}<<16);
    SendMessageW(window.handle,WM_KEYUP,0x1d,(LPARAM{0x11}<<16)|(LPARAM{1}<<31));
    JET_CHECK(adapter.Poll().count==0&&forwarded==2);
    SendMessageW(window.handle,WM_LBUTTONDOWN,1,LPARAM{10}|(LPARAM{20}<<16));
    SendMessageW(window.handle,WM_LBUTTONUP,0,LPARAM{10}|(LPARAM{20}<<16));
    const auto result=adapter.Poll();JET_CHECK(result.count==4);
    JET_CHECK(result.values[1].button==JetEngine::Application::InputButton::MouseLeft);
    adapter.Shutdown();SendMessageW(window.handle,WM_KEYDOWN,'W',LPARAM{0x11}<<16);
    JET_CHECK(forwarded==3&&adapter.Poll().count==0);
}
JET_TEST("Native Windows adapter refuses another keyboard owner without replacing it"){
    TestWindow first,second;NativeInputAdapter owner,contender;
    JET_CHECK(owner.Attach(first.handle));JET_CHECK(!contender.Attach(second.handle));
    owner.Shutdown();JET_CHECK(contender.Attach(second.handle));contender.Shutdown();
}
JET_TEST("Native Windows adapter teardown preserves a newer raw keyboard owner"){
    TestWindow first,second;NativeInputAdapter adapter;JET_CHECK(adapter.Attach(first.handle));
    RAWINPUTDEVICE replacement{1,6,0,second.handle};JET_CHECK(RegisterRawInputDevices(&replacement,1,sizeof(replacement))!=FALSE);
    adapter.Shutdown();NativeInputAdapter contender;JET_CHECK(!contender.Attach(first.handle));
    RAWINPUTDEVICE remove{1,6,RIDEV_REMOVE,nullptr};JET_CHECK(RegisterRawInputDevices(&remove,1,sizeof(remove))!=FALSE);
    JET_CHECK(contender.Attach(first.handle));contender.Shutdown();
}
JET_TEST("Native Windows subclass detaches on window destruction before owner storage expires"){
    TestWindow window;NativeInputAdapter adapter;JET_CHECK(adapter.Attach(window.handle));
    DestroyWindow(window.handle);window.handle=nullptr;JET_CHECK(adapter.IsClosed());adapter.Shutdown();
}
JET_TEST("Native Windows capture loss releases a held mouse without losing ordinary click edges"){
    TestWindow window,other;NativeInputAdapter adapter;JET_CHECK(adapter.Attach(window.handle));
    SendMessageW(window.handle,WM_SETFOCUS,0,0);InputSampleAssembler assembler;(void)assembler.Assemble(adapter.Poll());
    SendMessageW(window.handle,WM_LBUTTONDOWN,1,LPARAM{10}|(LPARAM{20}<<16));
    JET_CHECK(GetCapture()==window.handle);JET_CHECK(assembler.Assemble(adapter.Poll()).IsDown(JetEngine::Application::InputButton::MouseLeft));
    (void)SetCapture(other.handle);
    const auto interrupted=assembler.Assemble(adapter.Poll());
    JET_CHECK(interrupted.WasReleased(JetEngine::Application::InputButton::MouseLeft)&&!interrupted.IsDown(JetEngine::Application::InputButton::MouseLeft));
    JET_CHECK(interrupted.discontinuity&&interrupted.pointerDeltaX==0);
    (void)ReleaseCapture();adapter.Shutdown();
}
#endif
