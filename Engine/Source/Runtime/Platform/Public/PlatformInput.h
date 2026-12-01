#pragma once

#include "InputEvents.h"
#include "InputSnapshot.h"

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace JetEngine::Platform {

// Source-independent values. contactKey is issued by the private adapter,
// never copied from a native pointer/contact identifier.
struct DeviceInputEvent final {
    Application::InputEventKind kind = Application::InputEventKind::PointerMove;
    Application::InputButton button = Application::InputButton::Count;
    std::uint64_t contactKey = 0;
    std::uint64_t sequence = 0;
    std::uint64_t observedMicroseconds = 0;
    std::uint64_t sourceMicroseconds = 0;
    float x = 0.0F;
    float y = 0.0F;
    float scrollDelta = 0.0F;
};

struct DeviceContactBaseline final {
    std::uint64_t key = 0;
    float x = 0.0F;
    float y = 0.0F;
};

struct DeviceEventBatch final {
    Application::InputCapabilities capabilities{};
    std::array<DeviceInputEvent, Application::kInputEventCapacity> values{};
    std::size_t count = 0;
    std::uint64_t sourceEpoch = 1;
    bool focused = true;
    bool baselineTrustworthy = false;
    bool lost = false;
    Application::InputButtonMask baselineHeld = 0;
    bool baselinePointerPresent = false;
    float baselinePointerX = 0.0F;
    float baselinePointerY = 0.0F;
    std::array<DeviceContactBaseline, Application::kInputContactCapacity> baselineContacts{};
    std::size_t baselineContactCount = 0;
};

struct InputAssemblyLimits final {
    std::uint64_t samples = UINT64_MAX;
    std::uint64_t epochs = UINT64_MAX;
    std::uint64_t activations = UINT64_MAX;
    std::uint64_t events = UINT64_MAX;
};

// Owner-thread transport shared by native adapters. Baseline describes the
// START of an epoch, never the final state after the queued transitions.
class NativeInputBuffer final {
public:
    using Trace = void (*)(std::uint64_t, const DeviceInputEvent&);

    static std::uint64_t ObservationTime() noexcept {
        const auto time = std::chrono::duration_cast<std::chrono::microseconds>(
                              std::chrono::steady_clock::now().time_since_epoch())
                              .count();
        return time > 0 ? static_cast<std::uint64_t>(time) : 0;
    }

    void DiscardSourceBefore(std::uint64_t time) noexcept {
        if (time > sourceCutoff_) {
            sourceCutoff_ = time;
        }
    }

    void SetTrace(Trace trace) noexcept {
        trace_ = trace;
    }
    void Capabilities(Application::InputCapabilities value) noexcept {
        capabilities_ = value;
    }

    bool Begin(bool focused, bool trustworthy = false, Application::InputButtonMask held = 0,
               bool pointer = false, float x = 0.0F, float y = 0.0F) noexcept {
        if (epoch_ == UINT64_MAX) {
            closed_ = true;
            return false;
        }
        ++epoch_;
        batch_ = {};
        batch_.sourceEpoch = epoch_;
        batch_.capabilities = capabilities_;
        batch_.focused = focused;
        batch_.baselineTrustworthy = trustworthy;
        batch_.baselineHeld = focused ? held : 0;
        batch_.baselinePointerPresent = focused && pointer;
        batch_.baselinePointerX = x;
        batch_.baselinePointerY = y;
        held_ = batch_.baselineHeld;
        contacts_ = {};
        lastSource_ = 0;
        return !closed_;
    }

    [[nodiscard]] bool IsClosed() const noexcept {
        return closed_;
    }
    [[nodiscard]] bool Focused() const noexcept {
        return batch_.focused;
    }
    [[nodiscard]] bool MouseButtonsDown() const noexcept {
        return (held_ & MouseMask()) != 0;
    }
    void DropPointerCapture() noexcept {
        Begin(batch_.focused, true, held_ & ~MouseMask());
    }
    [[nodiscard]] bool Lost() const noexcept {
        return batch_.lost;
    }
    [[nodiscard]] std::uint64_t LastSequence() const noexcept {
        return sequence_;
    }
    [[nodiscard]] std::uint64_t LossCount() const noexcept {
        return losses_;
    }

    void Lose() noexcept {
        batch_.count = 0;
        batch_.lost = true;
        held_ = 0;
        contacts_ = {};
        if (losses_ == UINT64_MAX) {
            closed_ = true;
        } else {
            ++losses_;
        }
    }

    void Button(Application::InputButton button, bool down, std::uint64_t time = 0) noexcept {
        const auto mask = Application::ToInputButtonMask(button);
        if (!mask || !CanCollect(time) || ((held_ & mask) != 0) == down) {
            return;
        }
        if (down) {
            held_ |= mask;
        } else {
            held_ &= ~mask;
        }
        DeviceInputEvent event{};
        event.kind =
            down ? Application::InputEventKind::ButtonDown : Application::InputEventKind::ButtonUp;
        event.button = button;
        Push(event, time);
    }

    void Pointer(float x, float y, std::uint64_t time = 0) noexcept {
        DeviceInputEvent event{};
        event.kind = Application::InputEventKind::PointerMove;
        event.x = x;
        event.y = y;
        Push(event, time);
    }

    void Wheel(float delta, std::uint64_t time = 0) noexcept {
        DeviceInputEvent event{};
        event.kind = Application::InputEventKind::Wheel;
        event.scrollDelta = delta;
        Push(event, time);
    }

    void Contact(Application::InputEventKind kind, std::int32_t nativeId, float x, float y,
                 std::uint64_t time) noexcept {
        if (!CanCollect(time)) {
            return;
        }
        ContactSlot* found = nullptr;
        ContactSlot* empty = nullptr;
        for (auto& slot : contacts_) {
            if (slot.active && slot.native == nativeId) {
                found = &slot;
            }
            if (!slot.active && !empty) {
                empty = &slot;
            }
        }
        if (kind == Application::InputEventKind::ContactDown) {
            if (found || !empty || activation_ == UINT64_MAX) {
                if (activation_ == UINT64_MAX) {
                    closed_ = true;
                }
                Lose();
                return;
            }
            *empty = {nativeId, ++activation_, x, y, true};
            found = empty;
        }
        if (!found) {
            return; // An unknown Move never creates a contact after focus loss.
        }
        DeviceInputEvent event{};
        event.kind = kind;
        event.contactKey = found->key;
        event.x = x;
        event.y = y;
        found->x = x;
        found->y = y;
        if (kind == Application::InputEventKind::ContactUp ||
            kind == Application::InputEventKind::ContactCancel) {
            found->active = false;
        }
        Push(event, time);
    }

    void CancelContacts(std::uint64_t time) noexcept {
        for (auto& slot : contacts_) {
            if (slot.active) {
                Contact(Application::InputEventKind::ContactCancel, slot.native, slot.x, slot.y,
                        time);
            }
        }
    }

    [[nodiscard]] DeviceEventBatch Drain() noexcept {
        auto result = batch_;
        batch_.count = 0;
        if (closed_) {
            result.focused = false;
            result.lost = true;
        }
        return result;
    }

private:
    static constexpr Application::InputButtonMask MouseMask() noexcept {
        return Application::ToInputButtonMask(Application::InputButton::MouseLeft) |
               Application::ToInputButtonMask(Application::InputButton::MouseRight) |
               Application::ToInputButtonMask(Application::InputButton::MouseMiddle);
    }

    struct ContactSlot final {
        std::int32_t native = 0;
        std::uint64_t key = 0;
        float x = 0.0F;
        float y = 0.0F;
        bool active = false;
    };

    [[nodiscard]] bool CanCollect(std::uint64_t source = 0) const noexcept {
        return !closed_ && !batch_.lost && batch_.focused &&
               (!sourceCutoff_ || source >= sourceCutoff_);
    }

    void Push(DeviceInputEvent event, std::uint64_t source) noexcept {
        if (!CanCollect(source)) {
            return;
        }
        if (batch_.count == batch_.values.size() || sequence_ == UINT64_MAX ||
            (source && source < lastSource_) || !std::isfinite(event.x) ||
            !std::isfinite(event.y) || !std::isfinite(event.scrollDelta)) {
            if (sequence_ == UINT64_MAX) {
                closed_ = true;
            }
            Lose();
            return;
        }
        event.sequence = ++sequence_;
        event.observedMicroseconds = ObservationTime();
        event.sourceMicroseconds = source;
        if (source) {
            lastSource_ = source;
        }
        if (trace_) {
            trace_(epoch_, event);
        }
        batch_.values[batch_.count++] = event;
    }

    Application::InputCapabilities capabilities_{};
    DeviceEventBatch batch_{};
    std::array<ContactSlot, Application::kInputContactCapacity> contacts_{};
    Application::InputButtonMask held_ = 0;
    std::uint64_t epoch_ = 0;
    std::uint64_t sequence_ = 0;
    std::uint64_t activation_ = 0;
    std::uint64_t lastSource_ = 0;
    std::uint64_t losses_ = 0;
    std::uint64_t sourceCutoff_ = 0;
    bool closed_ = false;
    Trace trace_ = nullptr;
};

class OrderedInputAssembler final {
public:
    explicit OrderedInputAssembler(InputAssemblyLimits limits = {}) : limits_(limits) {
    }

    void QueueInterruption() noexcept {
        interruption_ = true;
    }

    void CloseEpoch() noexcept {
        contacts_ = {};
        held_ = 0;
        sourceEpoch_ = 0;
        focused_ = false;
        interruption_ = false;
        mouseComparable_ = false;
        mousePresent_ = false;
    }

    [[nodiscard]] bool IsClosed() const noexcept {
        return closed_;
    }

    [[nodiscard]] Application::InputSnapshot Assemble(const DeviceEventBatch& input,
                                                      std::uint64_t& sampleSequence) noexcept {
        if (closed_ || sampleSequence >= limits_.samples) {
            closed_ = true;
            return {};
        }
        Application::InputSnapshot output{};
        output.sampleSequence = sampleSequence++;
        if (sourceEpoch_ && input.sourceEpoch < sourceEpoch_) {
            Fill(output);
            return output;
        }
        auto candidate = *this;
        const bool malformed =
            !input.sourceEpoch || input.count > input.values.size() || input.lost;
        if (!malformed && candidate.Apply(input, output)) {
            *this = candidate;
            return output;
        }
        if (candidate.closed_) {
            closed_ = true;
        }
        output = {};
        output.sampleSequence = sampleSequence - 1;
        if (!ChangeEpoch(output)) {
            closed_ = true;
            return output;
        }
        sourceEpoch_ = input.sourceEpoch;
        focused_ = input.focused;
        interruption_ = false;
        output.discontinuity = true;
        Fill(output);
        return output;
    }

private:
    using Kind = Application::InputEventKind;

    struct Contact final {
        std::uint64_t key = 0;
        Application::InputContactSnapshot snapshot{};
        bool active = false;
    };

    bool Emit(Application::InputSnapshot& out, Application::InputEvent event) noexcept {
        if (out.events.count == out.events.values.size()) {
            return false;
        }
        if (eventSequence_ >= limits_.events) {
            closed_ = true;
            return false;
        }
        event.sequence = ++eventSequence_;
        out.events.values[out.events.count++] = event;
        return true;
    }

    bool ChangeEpoch(Application::InputSnapshot& out) noexcept {
        if (epoch_ >= limits_.epochs) {
            closed_ = true;
            return false;
        }
        ++epoch_;
        out.released |= held_;
        for (std::uint8_t i = 0; i < static_cast<std::uint8_t>(Application::InputButton::Count);
             ++i) {
            const auto button = static_cast<Application::InputButton>(i);
            if (!(held_ & Application::ToInputButtonMask(button))) {
                continue;
            }
            Application::InputEvent event{};
            event.kind = Kind::ButtonUp;
            event.button = button;
            event.synthetic = true;
            if (!Emit(out, event)) {
                return false;
            }
        }
        for (auto& contact : contacts_) {
            if (!contact.active) {
                continue;
            }
            Application::InputEvent event{};
            event.kind = Kind::ContactCancel;
            event.contact = contact.snapshot.id;
            event.x = contact.snapshot.x;
            event.y = contact.snapshot.y;
            event.synthetic = true;
            if (!Emit(out, event)) {
                return false;
            }
        }
        contacts_ = {};
        held_ = 0;
        mouseComparable_ = false;
        mousePresent_ = false;
        lastSequence_ = 0;
        lastObserved_ = 0;
        lastSourceTime_ = 0;
        return true;
    }

    bool Activate(Contact& contact, std::uint64_t key, float x, float y) noexcept {
        if (!key || activation_ >= limits_.activations) {
            if (key) {
                closed_ = true;
            }
            return false;
        }
        contact = {};
        contact.key = key;
        contact.active = true;
        contact.snapshot.id = {epoch_, ++activation_};
        contact.snapshot.x = x;
        contact.snapshot.y = y;
        return true;
    }

    bool Apply(const DeviceEventBatch& input, Application::InputSnapshot& out) noexcept {
        capabilities_ = input.capabilities;
        for (auto& contact : contacts_) {
            contact.snapshot.deltaX = 0.0F;
            contact.snapshot.deltaY = 0.0F;
        }
        const bool newEpoch =
            input.sourceEpoch != sourceEpoch_ || input.focused != focused_ || interruption_;
        if (newEpoch) {
            const bool wasActive = epoch_ != 0;
            if (!ChangeEpoch(out)) {
                return false;
            }
            out.discontinuity = wasActive;
            sourceEpoch_ = input.sourceEpoch;
            focused_ = input.focused;
            interruption_ = false;
            if (focused_ && input.baselineTrustworthy) {
                constexpr auto validMask =
                    (Application::InputButtonMask{1}
                     << static_cast<unsigned>(Application::InputButton::Count)) -
                    1;
                if ((input.baselineHeld & ~validMask) ||
                    input.baselineContactCount > contacts_.size()) {
                    return false;
                }
                held_ = input.baselineHeld;
                if (input.baselinePointerPresent) {
                    if (!std::isfinite(input.baselinePointerX) ||
                        !std::isfinite(input.baselinePointerY)) {
                        return false;
                    }
                    mouseX_ = input.baselinePointerX;
                    mouseY_ = input.baselinePointerY;
                    mousePresent_ = true;
                }
                for (std::size_t i = 0; i < input.baselineContactCount; ++i) {
                    const auto& baseline = input.baselineContacts[i];
                    if (!std::isfinite(baseline.x) || !std::isfinite(baseline.y)) {
                        return false;
                    }
                    for (std::size_t j = 0; j < i; ++j) {
                        if (input.baselineContacts[j].key == baseline.key) {
                            return false;
                        }
                    }
                    if (!Activate(contacts_[i], baseline.key, baseline.x, baseline.y)) {
                        return false;
                    }
                }
            }
        }
        if (!focused_) {
            Fill(out);
            return true;
        }
        for (std::size_t i = 0; i < input.count; ++i) {
            const auto& raw = input.values[i];
            if (!raw.sequence || raw.sequence <= lastSequence_ ||
                raw.observedMicroseconds < lastObserved_ ||
                (raw.sourceMicroseconds && raw.sourceMicroseconds < lastSourceTime_) ||
                !std::isfinite(raw.x) || !std::isfinite(raw.y) || !std::isfinite(raw.scrollDelta)) {
                return false;
            }
            lastSequence_ = raw.sequence;
            lastObserved_ = raw.observedMicroseconds;
            if (raw.sourceMicroseconds) {
                lastSourceTime_ = raw.sourceMicroseconds;
            }
            Application::InputEvent event{};
            event.kind = raw.kind;
            event.button = raw.button;
            event.x = raw.x;
            event.y = raw.y;
            event.observedMicroseconds = raw.observedMicroseconds;
            event.sourceMicroseconds = raw.sourceMicroseconds;
            event.scrollDelta = raw.scrollDelta;
            switch (raw.kind) {
            case Kind::ButtonDown:
            case Kind::ButtonUp: {
                const auto mask = Application::ToInputButtonMask(raw.button);
                if (!mask) {
                    return false;
                }
                if (raw.kind == Kind::ButtonDown) {
                    if (held_ & mask) {
                        continue;
                    }
                    held_ |= mask;
                    out.pressed |= mask;
                } else {
                    if (!(held_ & mask)) {
                        continue;
                    }
                    held_ &= ~mask;
                    out.released |= mask;
                }
                break;
            }
            case Kind::PointerMove:
                if (mouseComparable_) {
                    event.deltaX = raw.x - mouseX_;
                    event.deltaY = raw.y - mouseY_;
                }
                if (!std::isfinite(event.deltaX) || !std::isfinite(event.deltaY)) {
                    return false;
                }
                out.pointerDeltaX += event.deltaX;
                out.pointerDeltaY += event.deltaY;
                if (!std::isfinite(out.pointerDeltaX) || !std::isfinite(out.pointerDeltaY)) {
                    return false;
                }
                mouseX_ = raw.x;
                mouseY_ = raw.y;
                mouseComparable_ = true;
                mousePresent_ = true;
                break;
            case Kind::Wheel:
                out.scrollDelta += raw.scrollDelta;
                if (!std::isfinite(out.scrollDelta)) {
                    return false;
                }
                break;
            case Kind::ContactDown:
            case Kind::ContactMove:
            case Kind::ContactUp:
            case Kind::ContactCancel: {
                Contact* found = nullptr;
                Contact* empty = nullptr;
                for (auto& contact : contacts_) {
                    if (contact.active && contact.key == raw.contactKey) {
                        found = &contact;
                    }
                    if (!contact.active && !empty) {
                        empty = &contact;
                    }
                }
                if (raw.kind == Kind::ContactDown) {
                    if (found || !empty || !Activate(*empty, raw.contactKey, raw.x, raw.y)) {
                        return false;
                    }
                    found = empty;
                }
                if (!found) {
                    continue; // Unknown baseline: no invented activation from Move/Up.
                }
                event.contact = found->snapshot.id;
                if (raw.kind == Kind::ContactMove) {
                    event.deltaX = raw.x - found->snapshot.x;
                    event.deltaY = raw.y - found->snapshot.y;
                    found->snapshot.deltaX += event.deltaX;
                    found->snapshot.deltaY += event.deltaY;
                    if (!std::isfinite(found->snapshot.deltaX) ||
                        !std::isfinite(found->snapshot.deltaY)) {
                        return false;
                    }
                }
                found->snapshot.x = raw.x;
                found->snapshot.y = raw.y;
                if (raw.kind == Kind::ContactUp || raw.kind == Kind::ContactCancel) {
                    found->active = false;
                }
                break;
            }
            default:
                return false;
            }
            if (!Emit(out, event)) {
                return false;
            }
        }
        Fill(out);
        return true;
    }

    void Fill(Application::InputSnapshot& out) const noexcept {
        out.capabilities = capabilities_;
        out.inputEpoch = epoch_;
        out.focused = focused_;
        out.down = held_;
        out.pointerX = mouseX_;
        out.pointerY = mouseY_;
        out.pointerPresent = mousePresent_;
        out.contactCount = 0;
        for (const auto& contact : contacts_) {
            if (contact.active) {
                out.contacts[out.contactCount++] = contact.snapshot;
            }
        }
    }

    InputAssemblyLimits limits_{};
    Application::InputCapabilities capabilities_{};
    std::array<Contact, Application::kInputContactCapacity> contacts_{};
    Application::InputButtonMask held_ = 0;
    std::uint64_t epoch_ = 0;
    std::uint64_t sourceEpoch_ = 0;
    std::uint64_t activation_ = 0;
    std::uint64_t eventSequence_ = 0;
    std::uint64_t lastSequence_ = 0;
    std::uint64_t lastObserved_ = 0;
    std::uint64_t lastSourceTime_ = 0;
    float mouseX_ = 0.0F;
    float mouseY_ = 0.0F;
    bool mouseComparable_ = false;
    bool mousePresent_ = false;
    bool focused_ = false;
    bool interruption_ = false;
    bool closed_ = false;
};

struct DeviceReading final {
    Application::InputButtonMask held{0};
    Application::InputButtonMask transient{0};
    float pointerX{0.0F};
    float pointerY{0.0F};
    bool hasPointer{false};
    bool wheelUp{false};
    bool wheelDown{false};
};

[[nodiscard]] inline Application::InputButtonMask MakeHeldMask(const float* values,
                                                               std::size_t count) noexcept {
    if (values == nullptr) {
        return Application::InputButtonMask{0};
    }
    constexpr std::size_t kMaxButtons = static_cast<std::size_t>(Application::InputButton::Count);
    const std::size_t limit = count < kMaxButtons ? count : kMaxButtons;
    Application::InputButtonMask mask{0};
    for (std::size_t index = 0; index < limit; ++index) {
        if (values[index] != 0.0F) {
            mask |= (Application::InputButtonMask{1} << index);
        }
    }
    return mask;
}

class InputSampleAssembler final {
public:
    InputSampleAssembler() = default;
    explicit InputSampleAssembler(InputAssemblyLimits limits) : ordered_(limits) {
    }

    InputSampleAssembler(const InputSampleAssembler&) = delete;
    InputSampleAssembler& operator=(const InputSampleAssembler&) = delete;

    [[nodiscard]] Application::InputSnapshot Assemble(const DeviceEventBatch& reading) noexcept {
        return ordered_.Assemble(reading, sequence_);
    }

    void QueueInterruption() noexcept {
        ordered_.QueueInterruption();
    }

    void CloseInputEpoch() noexcept {
        ordered_.CloseEpoch();
        previousHeld_ = 0;
        hasPreviousPointer_ = false;
        phase_ = Phase::Baseline;
    }

    [[nodiscard]] bool IsClosed() const noexcept {
        return ordered_.IsClosed();
    }
    [[nodiscard]] Application::InputSnapshot Assemble(const DeviceReading& reading) noexcept;
    [[nodiscard]] Application::InputSnapshot Interrupt() noexcept;
    [[nodiscard]] std::uint64_t NextSequence() const noexcept {
        return sequence_;
    }
    [[nodiscard]] bool IsBaselinePending() const noexcept {
        return phase_ == Phase::Baseline;
    }

private:
    enum class Phase : std::uint8_t { Baseline, Normal };
    Application::InputButtonMask previousHeld_{0};
    float previousPointerX_{0.0F};
    float previousPointerY_{0.0F};
    bool hasPreviousPointer_{false};
    std::uint64_t sequence_{0};
    Phase phase_{Phase::Baseline};
    OrderedInputAssembler ordered_{};
};

inline Application::InputSnapshot
InputSampleAssembler::Assemble(const DeviceReading& reading) noexcept {
    Application::InputSnapshot sample{};
    sample.down = reading.held;
    if (phase_ == Phase::Baseline) {
        phase_ = Phase::Normal;
    } else {
        const Application::InputButtonMask transient = reading.transient & ~reading.held;
        sample.pressed = (reading.held | transient) & ~previousHeld_;
        sample.released = (previousHeld_ | transient) & ~reading.held;
    }
    if (reading.hasPointer) {
        sample.pointerX = reading.pointerX;
        sample.pointerY = reading.pointerY;
        if (hasPreviousPointer_) {
            sample.pointerDeltaX = reading.pointerX - previousPointerX_;
            sample.pointerDeltaY = reading.pointerY - previousPointerY_;
        }
        previousPointerX_ = reading.pointerX;
        previousPointerY_ = reading.pointerY;
        hasPreviousPointer_ = true;
    } else {
        sample.pointerX = previousPointerX_;
        sample.pointerY = previousPointerY_;
        hasPreviousPointer_ = false;
    }
    sample.scrollDelta = (reading.wheelUp ? 1.0F : 0.0F) - (reading.wheelDown ? 1.0F : 0.0F);
    previousHeld_ = reading.held;
    sample.sampleSequence = sequence_;
    ++sequence_;
    return sample;
}

inline Application::InputSnapshot InputSampleAssembler::Interrupt() noexcept {
    Application::InputSnapshot sample{};
    sample.down = 0;
    sample.pressed = 0;
    sample.released = previousHeld_;
    sample.pointerX = previousPointerX_;
    sample.pointerY = previousPointerY_;
    sample.sampleSequence = sequence_;
    ++sequence_;

    previousHeld_ = 0;
    hasPreviousPointer_ = false;
    phase_ = Phase::Baseline;
    return sample;
}

// Host focus gate supplements the native source epoch. Losing focus queues
// interruption; it never invokes a gameplay tick from a lifecycle callback.
class InputFocusTracker final {
public:
    enum class Transition : std::uint8_t { Unchanged, Lost, Regained };

    InputFocusTracker() = default;
    InputFocusTracker(const InputFocusTracker&) = delete;
    InputFocusTracker& operator=(const InputFocusTracker&) = delete;

    [[nodiscard]] Transition Observe(bool focused) noexcept {
        const bool previous = focused_;
        focused_ = focused;
        if (previous == focused) {
            return Transition::Unchanged;
        }
        return focused ? Transition::Regained : Transition::Lost;
    }

    [[nodiscard]] bool IsFocused() const noexcept {
        return focused_;
    }

private:
    bool focused_ = true;
};

} // namespace JetEngine::Platform
