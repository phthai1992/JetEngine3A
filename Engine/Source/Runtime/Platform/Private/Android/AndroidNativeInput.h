#pragma once

#include "PlatformInput.h"

#include <android/input.h>
#include <android_native_app_glue.h>

#include <cstdint>

namespace JetEngine::Platform::Private {

// Owner-thread Android NDK input collector attached to android_app::onInputEvent
// and android_app::onAppCmd. Preserves 256-event / 10-contact bounds, oldest-first
// motion history, and monotonic input-epoch rebaselining.
class AndroidNativeInput final {
public:
    AndroidNativeInput() = default;
    ~AndroidNativeInput() {
        Shutdown();
    }

    AndroidNativeInput(const AndroidNativeInput&) = delete;
    AndroidNativeInput& operator=(const AndroidNativeInput&) = delete;

    [[nodiscard]] bool Attach(android_app* app) noexcept;
    void Shutdown() noexcept;
    void QueueRebaseline() noexcept;
    [[nodiscard]] DeviceEventBatch Poll() noexcept;
    [[nodiscard]] bool IsClosed() const noexcept {
        return buffer_.IsClosed() || !attached_;
    }
    void SetTrace(NativeInputBuffer::Trace trace) noexcept {
        buffer_.SetTrace(trace);
    }
    [[nodiscard]] std::uint64_t LastNativeSequence() const noexcept {
        return buffer_.LastSequence();
    }
    [[nodiscard]] std::uint64_t LossCount() const noexcept {
        return buffer_.LossCount();
    }

    [[nodiscard]] static Application::InputButton
    PhysicalKeyFromAndroidKeyCode(std::int32_t keyCode) noexcept;

private:
    static std::int32_t InputCallback(android_app* app, AInputEvent* event);
    static void CommandCallback(android_app* app, std::int32_t command);

    void Rebaseline(bool focused) noexcept;
    void Collect(AInputEvent* event) noexcept;

    static AndroidNativeInput* owner_;

    NativeInputBuffer buffer_{};
    android_app* app_ = nullptr;
    std::int32_t (*previousInput_)(android_app*, AInputEvent*) = nullptr;
    void (*previousCommand_)(android_app*, std::int32_t) = nullptr;
    bool attached_ = false;
};

} // namespace JetEngine::Platform::Private
