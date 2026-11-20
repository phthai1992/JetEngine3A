#include "TestFramework.h"

#include "PlatformInput.h"
#if defined(_WIN32)
#include "Windows/Win32NativeInput.h"
#elif defined(__ANDROID__)
#include "Android/AndroidNativeInput.h"
#include <android/keycodes.h>
#endif

namespace {

using namespace JetEngine;
using Application::InputButton;
using Application::InputEventKind;
using Platform::DeviceEventBatch;
using Platform::InputAssemblyLimits;
using Platform::InputFocusTracker;
using Platform::InputSampleAssembler;
using Platform::NativeInputBuffer;
#if defined(_WIN32)
using Platform::Private::Win32NativeInput;
#elif defined(__ANDROID__)
using Platform::Private::AndroidNativeInput;
#endif

DeviceEventBatch EventBaseline(std::uint64_t epoch = 1) {
    DeviceEventBatch batch{};
    batch.sourceEpoch = epoch;
    batch.focused = true;
    batch.baselineTrustworthy = true;
    return batch;
}

void AddDeviceEvent(DeviceEventBatch& batch,
                    InputEventKind kind,
                    std::uint64_t sequence,
                    InputButton button = InputButton::Count,
                    std::uint64_t contact = 0,
                    float x = 0.0F,
                    float y = 0.0F) {
    auto& event = batch.values[batch.count++];
    event.kind = kind;
    event.sequence = sequence;
    event.observedMicroseconds = sequence * 100;
    event.button = button;
    event.contactKey = contact;
    event.x = x;
    event.y = y;
}

#if defined(_WIN32)
int gForwardedLegacyKeyMessages = 0;
LRESULT CALLBACK TestPriorWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_KEYDOWN || message == WM_KEYUP) {
        ++gForwardedLegacyKeyMessages;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

struct Win32TestWindow final {
    HWND handle = nullptr;
    Win32TestWindow() {
        WNDCLASSW kind{};
        kind.lpfnWndProc = &TestPriorWindowProc;
        kind.hInstance = GetModuleHandleW(nullptr);
        kind.lpszClassName = L"JetEngine.Platform.Win32Input.Test";
        RegisterClassW(&kind);
        handle = CreateWindowW(kind.lpszClassName,
                               L"Platform Win32 input test",
                               WS_OVERLAPPED,
                               0,
                               0,
                               10,
                               10,
                               nullptr,
                               nullptr,
                               kind.hInstance,
                               nullptr);
    }
    ~Win32TestWindow() {
        if (handle != nullptr) {
            DestroyWindow(handle);
        }
    }
};
#endif

JET_TEST("Platform NativeInputBuffer preserves short edges and enforces 10-contact / 256-event caps") {
    NativeInputBuffer buffer;
    buffer.Begin(true, true);
    InputSampleAssembler assembler;
    (void)assembler.Assemble(buffer.Drain());

    buffer.Button(InputButton::W, true);
    buffer.Button(InputButton::W, true);
    buffer.Button(InputButton::W, false);
    const auto batch = buffer.Drain();
    JET_CHECK(batch.count == 2 && batch.baselineHeld == 0);
    const auto sample = assembler.Assemble(batch);
    JET_CHECK(sample.WasPressed(InputButton::W) && sample.WasReleased(InputButton::W) &&
              !sample.IsDown(InputButton::W));

    buffer.Begin(true);
    for (int id = 0; id < 10; ++id) {
        buffer.Contact(InputEventKind::ContactDown, id, static_cast<float>(id), 0.0F, 100);
    }
    const auto downs = buffer.Drain();
    JET_CHECK(downs.count == 10);
    buffer.Contact(InputEventKind::ContactDown, 11, 0.0F, 0.0F, 200);
    JET_CHECK(buffer.Drain().lost && buffer.LossCount() == 1);

    buffer.Begin(true);
    for (int i = 0; i < 257; ++i) {
        buffer.Pointer(static_cast<float>(i), 0.0F);
    }
    const auto overflow = buffer.Drain();
    JET_CHECK(overflow.lost && overflow.count == 0);
}

JET_TEST("Platform OrderedInputAssembler handles interruption, regressive timestamps, and counter limits") {
    InputSampleAssembler assembler;
    auto batch = EventBaseline();
    (void)assembler.Assemble(batch);
    AddDeviceEvent(batch, InputEventKind::ButtonDown, 1, InputButton::W);
    AddDeviceEvent(batch, InputEventKind::ContactDown, 2, InputButton::Count, 7, 10.0F, 20.0F);
    const auto first = assembler.Assemble(batch);
    JET_CHECK(first.IsDown(InputButton::W) && first.contactCount == 1);

    assembler.QueueInterruption();
    batch.count = 0;
    batch.focused = false;
    const auto cancelled = assembler.Assemble(batch);
    JET_CHECK(cancelled.discontinuity && cancelled.inputEpoch > first.inputEpoch);
    JET_CHECK(cancelled.WasReleased(InputButton::W) && cancelled.down == 0 &&
              cancelled.contactCount == 0);

    InputAssemblyLimits limits{};
    limits.samples = 2;
    InputSampleAssembler limited(limits);
    auto base = EventBaseline();
    JET_CHECK(limited.Assemble(base).sampleSequence == 0);
    JET_CHECK(limited.Assemble(base).sampleSequence == 1);
    (void)limited.Assemble(base);
    JET_CHECK(limited.IsClosed());
}

JET_TEST("Platform InputFocusTracker reports Unchanged, Lost, and Regained transitions") {
    InputFocusTracker tracker;
    JET_CHECK(tracker.IsFocused());
    JET_CHECK(tracker.Observe(true) == InputFocusTracker::Transition::Unchanged);
    JET_CHECK(tracker.Observe(false) == InputFocusTracker::Transition::Lost);
    JET_CHECK(!tracker.IsFocused());
    JET_CHECK(tracker.Observe(false) == InputFocusTracker::Transition::Unchanged);
    JET_CHECK(tracker.Observe(true) == InputFocusTracker::Transition::Regained);
    JET_CHECK(tracker.IsFocused());
}

#if defined(_WIN32)
JET_TEST("Platform Win32NativeInput decodes physical scancodes including extended keys") {
    JET_CHECK(Win32NativeInput::PhysicalKeyFromScanCode(0x01, false) == InputButton::Escape);
    JET_CHECK(Win32NativeInput::PhysicalKeyFromScanCode(0x1c, false) == InputButton::Enter);
    JET_CHECK(Win32NativeInput::PhysicalKeyFromScanCode(0x1c, true) == InputButton::Enter);
    JET_CHECK(Win32NativeInput::PhysicalKeyFromScanCode(0x39, false) == InputButton::Space);
    JET_CHECK(Win32NativeInput::PhysicalKeyFromScanCode(0x11, false) == InputButton::W);
    JET_CHECK(Win32NativeInput::PhysicalKeyFromScanCode(0x1e, false) == InputButton::A);
    JET_CHECK(Win32NativeInput::PhysicalKeyFromScanCode(0x1f, false) == InputButton::S);
    JET_CHECK(Win32NativeInput::PhysicalKeyFromScanCode(0x20, false) == InputButton::D);
    JET_CHECK(Win32NativeInput::PhysicalKeyFromScanCode(0x4b, true) == InputButton::Left);
    JET_CHECK(Win32NativeInput::PhysicalKeyFromScanCode(0x4d, true) == InputButton::Right);
    JET_CHECK(Win32NativeInput::PhysicalKeyFromScanCode(0x48, true) == InputButton::Up);
    JET_CHECK(Win32NativeInput::PhysicalKeyFromScanCode(0x50, true) == InputButton::Down);
    JET_CHECK(Win32NativeInput::PhysicalKeyFromScanCode(0x4b, false) == InputButton::Count);
}

JET_TEST("Platform Win32NativeInput subclass forwards legacy keys, enforces exclusive keyboard owner, and handles capture loss") {
    Win32TestWindow first;
    Win32TestWindow second;
    JET_CHECK(first.handle != nullptr && second.handle != nullptr);

    Win32NativeInput owner;
    Win32NativeInput contender;
    JET_CHECK(owner.Attach(first.handle));
    JET_CHECK(!contender.Attach(second.handle));

    SendMessageW(first.handle, WM_SETFOCUS, 0, 0);
    (void)owner.Poll();
    gForwardedLegacyKeyMessages = 0;

    // Legacy WM_KEYDOWN/WM_KEYUP must forward untouched without duplicate input delivery.
    SendMessageW(first.handle, WM_KEYDOWN, 'W', LPARAM{0x11} << 16);
    SendMessageW(first.handle, WM_KEYUP, 'W', (LPARAM{0x11} << 16) | (LPARAM{1} << 31));
    JET_CHECK(owner.Poll().count == 0 && gForwardedLegacyKeyMessages == 2);

    // Mouse click edges and capture loss.
    InputSampleAssembler assembler;
    (void)assembler.Assemble(owner.Poll());
    SendMessageW(first.handle, WM_LBUTTONDOWN, 1, LPARAM{10} | (LPARAM{20} << 16));
    JET_CHECK(GetCapture() == first.handle);
    JET_CHECK(assembler.Assemble(owner.Poll()).IsDown(InputButton::MouseLeft));
    (void)SetCapture(second.handle);
    const auto interrupted = assembler.Assemble(owner.Poll());
    JET_CHECK(interrupted.WasReleased(InputButton::MouseLeft) &&
              !interrupted.IsDown(InputButton::MouseLeft));
    JET_CHECK(interrupted.discontinuity && interrupted.pointerDeltaX == 0.0F);
    (void)ReleaseCapture();

    owner.Shutdown();
    JET_CHECK(contender.Attach(second.handle));
    DestroyWindow(second.handle);
    second.handle = nullptr;
    JET_CHECK(contender.IsClosed());
    contender.Shutdown();
}
#elif defined(__ANDROID__)
JET_TEST("Platform AndroidNativeInput decodes Android keycodes to InputButton") {
    JET_CHECK(AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(AKEYCODE_ESCAPE) == InputButton::Escape);
    JET_CHECK(AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(AKEYCODE_BACK) == InputButton::Escape);
    JET_CHECK(AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(AKEYCODE_ENTER) == InputButton::Enter);
    JET_CHECK(AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(AKEYCODE_NUMPAD_ENTER) == InputButton::Enter);
    JET_CHECK(AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(AKEYCODE_SPACE) == InputButton::Space);
    JET_CHECK(AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(AKEYCODE_DPAD_LEFT) == InputButton::Left);
    JET_CHECK(AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(AKEYCODE_DPAD_RIGHT) == InputButton::Right);
    JET_CHECK(AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(AKEYCODE_DPAD_UP) == InputButton::Up);
    JET_CHECK(AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(AKEYCODE_DPAD_DOWN) == InputButton::Down);
    JET_CHECK(AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(AKEYCODE_W) == InputButton::W);
    JET_CHECK(AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(AKEYCODE_A) == InputButton::A);
    JET_CHECK(AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(AKEYCODE_S) == InputButton::S);
    JET_CHECK(AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(AKEYCODE_D) == InputButton::D);
    JET_CHECK(AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(AKEYCODE_UNKNOWN) == InputButton::Count);
}
#endif

} // namespace
