#include "Win32NativeInput.h"

#include <windowsx.h>
#pragma comment(lib, "Comctl32.lib")

namespace JetEngine::Platform::Private {
namespace {

using Button = Application::InputButton;

constexpr int kVirtualKeys[] = {
    VK_ESCAPE, VK_RETURN, VK_SPACE, VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN,
    'W',       'A',       'S',      'D',     VK_LBUTTON, VK_RBUTTON, VK_MBUTTON,
};
constexpr UINT kScanCodes[] = {
    0x01, 0x1c, 0x39, 0xe04b, 0xe04d, 0xe048, 0xe050, 0x11, 0x1e, 0x1f, 0x20,
};
static_assert(sizeof(kVirtualKeys) / sizeof(kVirtualKeys[0]) == kWin32InputBindingCount);

bool KeyboardOwner(HWND& owner) noexcept {
    // Fixed stack list avoids allocation during collection and refuses ambiguous
    // process state rather than replacing another library's registration.
    RAWINPUTDEVICE devices[64]{};
    UINT count = 64;
    const UINT copied = GetRegisteredRawInputDevices(devices, &count, sizeof(RAWINPUTDEVICE));
    if (copied == UINT(-1)) {
        return false;
    }
    owner = nullptr;
    for (UINT i = 0; i < copied; ++i) {
        if (devices[i].usUsagePage == 1 && devices[i].usUsage == 6) {
            // Null also denotes an existing foreground registration, so use an
            // invalid sentinel to distinguish it from no registered collection.
            owner = devices[i].hwndTarget ? devices[i].hwndTarget
                                          : reinterpret_cast<HWND>(UINT_PTR{1});
            return true;
        }
    }
    return true;
}

} // namespace

Application::InputButton Win32NativeInput::PhysicalKeyFromScanCode(UINT scan,
                                                                   bool extended) noexcept {
    if (extended) {
        scan |= 0xe000;
    }
    if (scan == 0xe01c) {
        return Button::Enter;
    }
    for (std::size_t i = 0; i < sizeof(kScanCodes) / sizeof(kScanCodes[0]); ++i) {
        if (scan == kScanCodes[i]) {
            return static_cast<Button>(i);
        }
    }
    return Button::Count;
}

bool Win32NativeInput::Attach(HWND window) noexcept {
    if (attached_) {
        return window_ == window;
    }
    if (!window || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) {
        return false;
    }
    window_ = window;
    buffer_.Capabilities({true, true, false, false, true});
    if (!RegisterKeyboard()) {
        window_ = nullptr;
        return false;
    }
    Rebaseline(GetFocus() == window);
    attached_ = SetWindowSubclass(window,
                                  &Message,
                                  reinterpret_cast<UINT_PTR>(this),
                                  reinterpret_cast<DWORD_PTR>(this)) != FALSE;
    if (!attached_) {
        RemoveKeyboard();
        window_ = nullptr;
    }
    return attached_ && !buffer_.IsClosed();
}

void Win32NativeInput::Shutdown() noexcept {
    RemoveKeyboard();
    ReleasePointerCapture();
    if (attached_) {
        RemoveWindowSubclass(window_, &Message, reinterpret_cast<UINT_PTR>(this));
    }
    attached_ = false;
    window_ = nullptr;
    buffer_.Begin(false);
    buffer_.SetTrace(nullptr);
}

bool Win32NativeInput::RegisterKeyboard() noexcept {
    HWND owner = nullptr;
    if (!KeyboardOwner(owner) || owner != nullptr) {
        return false;
    }
    RAWINPUTDEVICE keyboard{1, 6, 0, window_};
    keyboardRegistered_ = RegisterRawInputDevices(&keyboard, 1, sizeof(keyboard)) != FALSE;
    return keyboardRegistered_;
}

void Win32NativeInput::RemoveKeyboard() noexcept {
    if (!keyboardRegistered_) {
        return;
    }
    HWND owner = nullptr;
    if (KeyboardOwner(owner) && owner == window_) {
        RAWINPUTDEVICE keyboard{1, 6, RIDEV_REMOVE, nullptr};
        (void)RegisterRawInputDevices(&keyboard, 1, sizeof(keyboard));
    }
    keyboardRegistered_ = false;
}

void Win32NativeInput::Rebaseline(bool focused) noexcept {
    Application::InputButtonMask held = 0;
    POINT position{};
    const bool pointer = focused && GetCursorPos(&position) && ScreenToClient(window_, &position);
    if (focused) {
        for (std::size_t i = 0; i < kWin32InputBindingCount; ++i) {
            const UINT code = i < sizeof(kScanCodes) / sizeof(kScanCodes[0])
                                  ? MapVirtualKeyExW(kScanCodes[i],
                                                     MAPVK_VSC_TO_VK_EX,
                                                     GetKeyboardLayout(0))
                                  : static_cast<UINT>(kVirtualKeys[i]);
            if (code && (GetAsyncKeyState(static_cast<int>(code)) & 0x8000)) {
                held |= Application::InputButtonMask{1} << i;
            }
        }
    }
    buffer_.Begin(focused,
                  true,
                  held,
                  pointer,
                  static_cast<float>(position.x),
                  static_cast<float>(position.y));
}

void Win32NativeInput::ReleasePointerCapture() noexcept {
    if (ownsCapture_ && GetCapture() == window_) {
        releasingCapture_ = true;
        (void)ReleaseCapture();
        releasingCapture_ = false;
    }
    ownsCapture_ = false;
}

LRESULT CALLBACK Win32NativeInput::Message(HWND window,
                                           UINT message,
                                           WPARAM wParam,
                                           LPARAM lParam,
                                           UINT_PTR id,
                                           DWORD_PTR data) {
    auto* self = reinterpret_cast<Win32NativeInput*>(data);
    switch (message) {
    case WM_SETFOCUS:
        self->Rebaseline(true);
        break;
    case WM_KILLFOCUS:
    case WM_CANCELMODE:
        self->Rebaseline(false);
        self->ReleasePointerCapture();
        break;
    case WM_ACTIVATEAPP:
        if (!wParam) {
            self->Rebaseline(false);
        }
        break;
    case WM_CAPTURECHANGED:
        self->ownsCapture_ = false;
        if (!self->releasingCapture_) {
            self->buffer_.DropPointerCapture();
        }
        break;
    case WM_INPUT: {
        RAWINPUTHEADER header{};
        UINT headerSize = sizeof(header);
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam),
                            RID_HEADER,
                            &header,
                            &headerSize,
                            sizeof(header)) == UINT(-1)) {
            self->buffer_.Lose();
            break;
        }
        if (header.dwType != RIM_TYPEKEYBOARD) {
            break;
        }
        RAWINPUT raw{};
        UINT size = sizeof(raw);
        const UINT copied = GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam),
                                            RID_INPUT,
                                            &raw,
                                            &size,
                                            sizeof(RAWINPUTHEADER));
        if (copied == UINT(-1)) {
            self->buffer_.Lose();
            break;
        }
        if (raw.data.keyboard.MakeCode == KEYBOARD_OVERRUN_MAKE_CODE) {
            self->buffer_.Lose();
            break;
        }
        if (!(raw.data.keyboard.Flags & RI_KEY_E1)) {
            self->buffer_.Button(
                PhysicalKeyFromScanCode(raw.data.keyboard.MakeCode,
                                        (raw.data.keyboard.Flags & RI_KEY_E0) != 0),
                (raw.data.keyboard.Flags & RI_KEY_BREAK) == 0);
        }
        break;
    }
    case WM_MOUSEMOVE:
        self->buffer_.Pointer(static_cast<float>(GET_X_LPARAM(lParam)),
                              static_cast<float>(GET_Y_LPARAM(lParam)));
        break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP: {
        self->buffer_.Pointer(static_cast<float>(GET_X_LPARAM(lParam)),
                              static_cast<float>(GET_Y_LPARAM(lParam)));
        const auto button = (message == WM_LBUTTONDOWN || message == WM_LBUTTONUP)
                                ? Button::MouseLeft
                                : (message == WM_RBUTTONDOWN || message == WM_RBUTTONUP)
                                      ? Button::MouseRight
                                      : Button::MouseMiddle;
        const bool down = message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN ||
                          message == WM_MBUTTONDOWN;
        self->buffer_.Button(button, down);
        if (down && self->buffer_.Focused() && !GetCapture()) {
            (void)SetCapture(window);
            self->ownsCapture_ = GetCapture() == window;
        }
        if (!down && !self->buffer_.MouseButtonsDown()) {
            self->ReleasePointerCapture();
        }
        break;
    }
    case WM_MOUSEWHEEL:
        self->buffer_.Wheel(static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA);
        break;
    case WM_NCDESTROY:
        self->ReleasePointerCapture();
        self->RemoveKeyboard();
        RemoveWindowSubclass(window, &Message, id);
        self->attached_ = false;
        self->window_ = nullptr;
        self->buffer_.Begin(false);
        break;
    default:
        break;
    }
    return DefSubclassProc(window, message, wParam, lParam);
}

void Win32NativeInput::QueueRebaseline() noexcept {
    if (attached_) {
        Rebaseline(buffer_.Focused());
    }
}

DeviceEventBatch Win32NativeInput::Poll() noexcept {
    auto result = buffer_.Drain();
    if (!attached_) {
        result.focused = false;
        result.lost = true;
    } else if (buffer_.Lost()) {
        Rebaseline(buffer_.Focused());
    }
    return result;
}

} // namespace JetEngine::Platform::Private
