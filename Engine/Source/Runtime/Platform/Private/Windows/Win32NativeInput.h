#pragma once

#include "PlatformInput.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <commctrl.h>

namespace JetEngine::Platform::Private {

inline constexpr std::size_t kWin32InputBindingCount =
    static_cast<std::size_t>(Application::InputButton::Count);

// Owner-thread Win32 input collector using SetWindowSubclass and exclusive
// foreground RawInput keyboard registration (usage page 1, usage 6).
class Win32NativeInput final {
public:
    Win32NativeInput() = default;
    ~Win32NativeInput() { Shutdown(); }

    Win32NativeInput(const Win32NativeInput&) = delete;
    Win32NativeInput& operator=(const Win32NativeInput&) = delete;

    [[nodiscard]] bool Attach(HWND window) noexcept;
    void Shutdown() noexcept;
    void QueueRebaseline() noexcept;
    [[nodiscard]] DeviceEventBatch Poll() noexcept;
    [[nodiscard]] bool IsClosed() const noexcept { return buffer_.IsClosed() || !attached_; }
    void SetTrace(NativeInputBuffer::Trace trace) noexcept { buffer_.SetTrace(trace); }
    [[nodiscard]] std::uint64_t LastNativeSequence() const noexcept {
        return buffer_.LastSequence();
    }
    [[nodiscard]] std::uint64_t LossCount() const noexcept { return buffer_.LossCount(); }

    [[nodiscard]] static Application::InputButton PhysicalKeyFromScanCode(
        UINT scan,
        bool extended) noexcept;

private:
    static LRESULT CALLBACK Message(HWND window,
                                    UINT message,
                                    WPARAM wParam,
                                    LPARAM lParam,
                                    UINT_PTR id,
                                    DWORD_PTR data);

    void Rebaseline(bool focused) noexcept;
    bool RegisterKeyboard() noexcept;
    void RemoveKeyboard() noexcept;
    void ReleasePointerCapture() noexcept;

    NativeInputBuffer buffer_{};
    HWND window_ = nullptr;
    bool attached_ = false;
    bool keyboardRegistered_ = false;
    bool ownsCapture_ = false;
    bool releasingCapture_ = false;
};

} // namespace JetEngine::Platform::Private
