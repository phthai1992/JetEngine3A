#include "Win32Window.h"

#include <string>

namespace JetEngine::Platform::Private {
namespace {

constexpr wchar_t kWindowClassName[] = L"JetEngine.Platform.Win32Window";

std::wstring Utf8ToWide(const std::string& input) {
    if (input.empty()) {
        return {};
    }
    const int required = MultiByteToWideChar(CP_UTF8,
                                             0,
                                             input.data(),
                                             static_cast<int>(input.size()),
                                             nullptr,
                                             0);
    if (required <= 0) {
        return L"JetEngine";
    }
    std::wstring output(static_cast<std::size_t>(required), L'\0');
    MultiByteToWideChar(CP_UTF8,
                        0,
                        input.data(),
                        static_cast<int>(input.size()),
                        output.data(),
                        required);
    return output;
}

} // namespace

Core::RuntimeResult Win32Window::Create(const PlatformWindowDesc& desc,
                                        WNDPROC wndProc,
                                        void* userData) {
    if (hwnd_ != nullptr) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "Platform.Win32Window.Create",
                                            "Window already created.");
    }
    if (!desc.IsUsable() || wndProc == nullptr) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Platform.Win32Window.Create",
                                            "Window descriptor or window procedure is invalid.");
    }

    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW existing{};
    if (!GetClassInfoExW(instance, kWindowClassName, &existing)) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
        wc.lpfnWndProc = wndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kWindowClassName;
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InitializationFailed,
                                                "Platform.Win32Window.RegisterClass",
                                                "Failed to register Win32 window class.");
        }
    }

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    if (desc.resizable) {
        style |= WS_THICKFRAME | WS_MAXIMIZEBOX;
    }
    DWORD exStyle = WS_EX_APPWINDOW;

    int windowX = CW_USEDEFAULT;
    int windowY = CW_USEDEFAULT;
    int windowWidth = static_cast<int>(desc.clientWidth);
    int windowHeight = static_cast<int>(desc.clientHeight);

    if (desc.startFullscreen) {
        style = WS_POPUP;
        exStyle = WS_EX_APPWINDOW;
        windowX = 0;
        windowY = 0;
        windowWidth = GetSystemMetrics(SM_CXSCREEN);
        windowHeight = GetSystemMetrics(SM_CYSCREEN);
    } else {
        RECT rect{0, 0, windowWidth, windowHeight};
        if (AdjustWindowRectEx(&rect, style, FALSE, exStyle)) {
            windowWidth = rect.right - rect.left;
            windowHeight = rect.bottom - rect.top;
        }
    }

    const std::wstring wideTitle = Utf8ToWide(desc.title);
    hwnd_ = CreateWindowExW(exStyle,
                            kWindowClassName,
                            wideTitle.c_str(),
                            style,
                            windowX,
                            windowY,
                            windowWidth,
                            windowHeight,
                            nullptr,
                            nullptr,
                            instance,
                            userData);
    if (hwnd_ == nullptr) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InitializationFailed,
                                            "Platform.Win32Window.CreateWindow",
                                            "CreateWindowExW failed.");
    }

    RefreshExtent();
    focused_ = GetFocus() == hwnd_;
    return Core::RuntimeResult::Success();
}

void Win32Window::Destroy() noexcept {
    if (hwnd_ != nullptr) {
        HWND target = hwnd_;
        hwnd_ = nullptr;
        DestroyWindow(target);
    }
    width_ = 0;
    height_ = 0;
    focused_ = false;
    minimized_ = false;
}

void Win32Window::OnNativeDestroyed() noexcept {
    hwnd_ = nullptr;
    width_ = 0;
    height_ = 0;
    focused_ = false;
    minimized_ = false;
}

void Win32Window::Show(bool show) noexcept {
    if (hwnd_ != nullptr) {
        ShowWindow(hwnd_, show ? SW_SHOW : SW_HIDE);
        UpdateWindow(hwnd_);
    }
}

void Win32Window::RefreshExtent() noexcept {
    if (hwnd_ == nullptr) {
        width_ = 0;
        height_ = 0;
        minimized_ = false;
        return;
    }
    minimized_ = IsIconic(hwnd_) != FALSE;
    RECT client{};
    if (GetClientRect(hwnd_, &client)) {
        width_ = client.right > client.left ? static_cast<std::uint32_t>(client.right - client.left) : 0;
        height_ = client.bottom > client.top ? static_cast<std::uint32_t>(client.bottom - client.top) : 0;
    } else {
        width_ = 0;
        height_ = 0;
    }
}

void Win32Window::OnSize(std::uint32_t width, std::uint32_t height, bool minimized) noexcept {
    minimized_ = minimized;
    width_ = minimized ? 0 : width;
    height_ = minimized ? 0 : height;
}

} // namespace JetEngine::Platform::Private
