#pragma once
#include "NativeInputBuffer.h"
#if defined(ANDROID)
#include <android_native_app_glue.h>
#else
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <commctrl.h>
#endif

namespace JetEngine::Launcher::Private {
inline constexpr std::size_t kNativeInputBindingCount=static_cast<std::size_t>(Application::InputButton::Count);
// Private SDK types only. Attach/Drain/Detach and callbacks run on the native
// app/window owner thread. No game callback or independent event loop.
class NativeInputAdapter final {
public:
    ~NativeInputAdapter(){Shutdown();}
    NativeInputAdapter()=default;
    NativeInputAdapter(const NativeInputAdapter&)=delete;
    NativeInputAdapter& operator=(const NativeInputAdapter&)=delete;
#if defined(ANDROID)
    bool Attach(android_app* app) noexcept;
#else
    bool Attach(HWND window) noexcept;
#endif
    void Shutdown() noexcept;
    void QueueRebaseline() noexcept;
    DeviceEventBatch Poll() noexcept;
    bool IsClosed() const noexcept{return buffer_.IsClosed()||!attached_;}
    void SetTrace(NativeInputBuffer::Trace trace) noexcept{buffer_.SetTrace(trace);}
    std::uint64_t LastNativeSequence() const noexcept{return buffer_.LastSequence();}
    std::uint64_t LossCount() const noexcept{return buffer_.LossCount();}
private:
    void Rebaseline(bool focused) noexcept;
    NativeInputBuffer buffer_{};
    bool attached_=false;
#if defined(ANDROID)
    static NativeInputAdapter* owner_; // one native host; never owns app->userData
    static std::int32_t Input(android_app*,AInputEvent*);
    static void Command(android_app*,std::int32_t);
    void Collect(AInputEvent*) noexcept;
    android_app* app_=nullptr;
    std::int32_t(*previousInput_)(android_app*,AInputEvent*)=nullptr;
    void(*previousCommand_)(android_app*,std::int32_t)=nullptr;
#else
    static LRESULT CALLBACK Message(HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR);
    HWND window_=nullptr;
    bool keyboardRegistered_=false;
    bool ownsCapture_=false,releasingCapture_=false;
    bool RegisterKeyboard() noexcept;
    void RemoveKeyboard() noexcept;
    void ReleasePointerCapture() noexcept;
#endif
};
} // namespace JetEngine::Launcher::Private
