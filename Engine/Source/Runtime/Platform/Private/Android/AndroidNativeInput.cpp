#include "AndroidNativeInput.h"

#include <android/keycodes.h>

#include <cstddef>

namespace JetEngine::Platform::Private {
namespace {

using Button = Application::InputButton;
using Kind = Application::InputEventKind;

std::uint64_t Microseconds(std::int64_t nanos) noexcept {
    return nanos > 0 ? static_cast<std::uint64_t>(nanos) / 1000 : 0;
}

} // namespace

AndroidNativeInput* AndroidNativeInput::owner_ = nullptr;

Application::InputButton AndroidNativeInput::PhysicalKeyFromAndroidKeyCode(
    std::int32_t keyCode) noexcept {
    switch (keyCode) {
    case AKEYCODE_ESCAPE:
    case AKEYCODE_BACK:
        return Button::Escape;
    case AKEYCODE_ENTER:
    case AKEYCODE_NUMPAD_ENTER:
        return Button::Enter;
    case AKEYCODE_SPACE:
        return Button::Space;
    case AKEYCODE_DPAD_LEFT:
        return Button::Left;
    case AKEYCODE_DPAD_RIGHT:
        return Button::Right;
    case AKEYCODE_DPAD_UP:
        return Button::Up;
    case AKEYCODE_DPAD_DOWN:
        return Button::Down;
    case AKEYCODE_W:
        return Button::W;
    case AKEYCODE_A:
        return Button::A;
    case AKEYCODE_S:
        return Button::S;
    case AKEYCODE_D:
        return Button::D;
    default:
        return Button::Count;
    }
}

bool AndroidNativeInput::Attach(android_app* app) noexcept {
    if (attached_) {
        return app_ == app;
    }
    if (app == nullptr || owner_ != nullptr) {
        return false;
    }
    app_ = app;
    previousInput_ = app->onInputEvent;
    previousCommand_ = app->onAppCmd;
    owner_ = this;
    buffer_.Capabilities({true, true, true, true, false});
    buffer_.DiscardSourceBefore(NativeInputBuffer::ObservationTime());
    Rebaseline(true);
    app->onInputEvent = &InputCallback;
    app->onAppCmd = &CommandCallback;
    attached_ = true;
    return !buffer_.IsClosed();
}

void AndroidNativeInput::Shutdown() noexcept {
    if (!attached_) {
        return;
    }
    if (app_->onInputEvent == &InputCallback) {
        app_->onInputEvent = previousInput_;
    }
    if (app_->onAppCmd == &CommandCallback) {
        app_->onAppCmd = previousCommand_;
    }
    if (owner_ == this) {
        owner_ = nullptr;
    }
    attached_ = false;
    app_ = nullptr;
    previousInput_ = nullptr;
    previousCommand_ = nullptr;
    buffer_.Begin(false);
    buffer_.SetTrace(nullptr);
}

void AndroidNativeInput::Rebaseline(bool focused) noexcept {
    if (!focused) {
        buffer_.DiscardSourceBefore(NativeInputBuffer::ObservationTime());
    }
    buffer_.Begin(focused);
}

std::int32_t AndroidNativeInput::InputCallback(android_app* app, AInputEvent* event) {
    auto* self = owner_;
    if (self == nullptr || self->app_ != app) {
        return 0;
    }
    // Copy before forwarding; the native queue owns event only for this call.
    self->Collect(event);
    const auto previous = self->previousInput_;
    return previous != nullptr ? previous(app, event) : 0;
}

void AndroidNativeInput::CommandCallback(android_app* app, std::int32_t command) {
    auto* self = owner_;
    if (self == nullptr || self->app_ != app) {
        return;
    }
    const auto previous = self->previousCommand_; // forwarding may call Exit/Init
    switch (command) {
    case APP_CMD_LOST_FOCUS:
    case APP_CMD_PAUSE:
    case APP_CMD_STOP:
    case APP_CMD_TERM_WINDOW:
    case APP_CMD_DESTROY:
        self->Rebaseline(false);
        break;
    case APP_CMD_GAINED_FOCUS:
        self->Rebaseline(true);
        break;
    case APP_CMD_WINDOW_RESIZED:
    case APP_CMD_CONTENT_RECT_CHANGED:
    case APP_CMD_CONFIG_CHANGED:
        self->buffer_.DiscardSourceBefore(NativeInputBuffer::ObservationTime());
        self->Rebaseline(self->buffer_.Focused());
        break;
    default:
        break;
    }
    if (previous != nullptr) {
        previous(app, command);
    }
}

void AndroidNativeInput::Collect(AInputEvent* event) noexcept {
    if (event == nullptr) {
        return;
    }
    const std::int32_t eventType = AInputEvent_getType(event);
    if (eventType == AINPUT_EVENT_TYPE_KEY) {
        const std::int32_t action = AKeyEvent_getAction(event);
        if (action == AKEY_EVENT_ACTION_DOWN || action == AKEY_EVENT_ACTION_UP) {
            buffer_.Button(PhysicalKeyFromAndroidKeyCode(AKeyEvent_getKeyCode(event)),
                           action == AKEY_EVENT_ACTION_DOWN,
                           Microseconds(AKeyEvent_getEventTime(event)));
        }
        return;
    }
    if (eventType != AINPUT_EVENT_TYPE_MOTION) {
        return;
    }

    const std::int32_t source = AInputEvent_getSource(event);
    const std::int32_t packed = AMotionEvent_getAction(event);
    const std::int32_t action = packed & AMOTION_EVENT_ACTION_MASK;
    const std::size_t count = AMotionEvent_getPointerCount(event);
    const std::uint64_t time = Microseconds(AMotionEvent_getEventTime(event));

    if ((source & AINPUT_SOURCE_TOUCHSCREEN) == AINPUT_SOURCE_TOUCHSCREEN ||
        (source & AINPUT_SOURCE_STYLUS) == AINPUT_SOURCE_STYLUS) {
        const auto index = static_cast<std::size_t>(
            (packed & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
            AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
        if (count > Application::kInputContactCapacity || (count > 0 && index >= count)) {
            buffer_.Lose();
            return;
        }
        if (action == AMOTION_EVENT_ACTION_CANCEL) {
            buffer_.CancelContacts(time);
            return;
        }
        // History is oldest first, followed by the current sample. It precedes
        // a pointer-up/down transition and uses native pointer IDs, not indices.
        const std::size_t historySize = AMotionEvent_getHistorySize(event);
        for (std::size_t h = 0; h < historySize; ++h) {
            const std::uint64_t histTime = Microseconds(AMotionEvent_getHistoricalEventTime(event, h));
            for (std::size_t p = 0; p < count; ++p) {
                buffer_.Contact(Kind::ContactMove,
                                AMotionEvent_getPointerId(event, p),
                                AMotionEvent_getHistoricalX(event, p, h),
                                AMotionEvent_getHistoricalY(event, p, h),
                                histTime);
            }
        }
        if (action == AMOTION_EVENT_ACTION_MOVE) {
            for (std::size_t p = 0; p < count; ++p) {
                buffer_.Contact(Kind::ContactMove,
                                AMotionEvent_getPointerId(event, p),
                                AMotionEvent_getX(event, p),
                                AMotionEvent_getY(event, p),
                                time);
            }
        } else if (count > 0 &&
                   (action == AMOTION_EVENT_ACTION_DOWN ||
                    action == AMOTION_EVENT_ACTION_POINTER_DOWN ||
                    action == AMOTION_EVENT_ACTION_UP ||
                    action == AMOTION_EVENT_ACTION_POINTER_UP)) {
            const bool down = (action == AMOTION_EVENT_ACTION_DOWN ||
                               action == AMOTION_EVENT_ACTION_POINTER_DOWN);
            // Preserve final coordinates of the other contacts in this packet.
            for (std::size_t p = 0; p < count; ++p) {
                if (p != index) {
                    buffer_.Contact(Kind::ContactMove,
                                    AMotionEvent_getPointerId(event, p),
                                    AMotionEvent_getX(event, p),
                                    AMotionEvent_getY(event, p),
                                    time);
                }
            }
            buffer_.Contact(down ? Kind::ContactDown : Kind::ContactUp,
                            AMotionEvent_getPointerId(event, index),
                            AMotionEvent_getX(event, index),
                            AMotionEvent_getY(event, index),
                            time);
        }
    } else if ((source & AINPUT_SOURCE_MOUSE) == AINPUT_SOURCE_MOUSE && count > 0) {
        buffer_.Pointer(AMotionEvent_getX(event, 0), AMotionEvent_getY(event, 0), time);
        const std::int32_t buttons = AMotionEvent_getButtonState(event);
        buffer_.Button(Button::MouseLeft, (buttons & AMOTION_EVENT_BUTTON_PRIMARY) != 0, time);
        buffer_.Button(Button::MouseRight, (buttons & AMOTION_EVENT_BUTTON_SECONDARY) != 0, time);
        buffer_.Button(Button::MouseMiddle, (buttons & AMOTION_EVENT_BUTTON_TERTIARY) != 0, time);
        if (action == AMOTION_EVENT_ACTION_SCROLL) {
            buffer_.Wheel(AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_VSCROLL, 0), time);
        }
    }
}

void AndroidNativeInput::QueueRebaseline() noexcept {
    buffer_.DiscardSourceBefore(NativeInputBuffer::ObservationTime());
    if (attached_) {
        Rebaseline(buffer_.Focused());
    }
}

DeviceEventBatch AndroidNativeInput::Poll() noexcept {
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
