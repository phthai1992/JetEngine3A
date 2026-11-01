#pragma once
#include "InputSnapshot.h"
#include <array>
#include <cmath>
#include <limits>

namespace JetEngine::Launcher::Private {
// Source-independent values. contactKey is issued by the private adapter,
// never copied from a native pointer/contact identifier.
struct DeviceInputEvent final {
    Application::InputEventKind kind = Application::InputEventKind::PointerMove;
    Application::InputButton button = Application::InputButton::Count;
    std::uint64_t contactKey = 0, sequence = 0;
    std::uint64_t observedMicroseconds = 0, sourceMicroseconds = 0;
    float x = 0, y = 0, scrollDelta = 0;
};
struct DeviceContactBaseline final { std::uint64_t key = 0; float x = 0, y = 0; };
struct DeviceEventBatch final {
    Application::InputCapabilities capabilities{};
    std::array<DeviceInputEvent, Application::kInputEventCapacity> values{};
    std::size_t count = 0;
    std::uint64_t sourceEpoch = 1;
    bool focused = true, baselineTrustworthy = false, lost = false;
    Application::InputButtonMask baselineHeld = 0;
    bool baselinePointerPresent = false;
    float baselinePointerX = 0, baselinePointerY = 0;
    std::array<DeviceContactBaseline, Application::kInputContactCapacity> baselineContacts{};
    std::size_t baselineContactCount = 0;
};
struct InputAssemblyLimits final {
    std::uint64_t samples = UINT64_MAX, epochs = UINT64_MAX;
    std::uint64_t activations = UINT64_MAX, events = UINT64_MAX;
};

class OrderedInputAssembler final {
public:
    explicit OrderedInputAssembler(InputAssemblyLimits limits = {}) : limits_(limits) {}
    void QueueInterruption() noexcept { interruption_ = true; }
    void CloseEpoch() noexcept {
        contacts_={}; held_=0; sourceEpoch_=0;
        focused_=interruption_=mouseComparable_=mousePresent_=false;
    }
    [[nodiscard]] bool IsClosed() const noexcept { return closed_; }
    Application::InputSnapshot Assemble(const DeviceEventBatch& input, std::uint64_t& sampleSequence) noexcept {
        if (closed_ || sampleSequence >= limits_.samples) { closed_ = true; return {}; }
        Application::InputSnapshot output{}; output.sampleSequence = sampleSequence++;
        if (sourceEpoch_ && input.sourceEpoch < sourceEpoch_) { Fill(output); return output; }
        auto candidate = *this;
        const bool malformed = !input.sourceEpoch || input.count > input.values.size() || input.lost;
        if (!malformed && candidate.Apply(input, output)) { *this = candidate; return output; }
        if (candidate.closed_) closed_ = true;
        output = {}; output.sampleSequence = sampleSequence - 1;
        if (!ChangeEpoch(output)) { closed_ = true; return output; }
        sourceEpoch_ = input.sourceEpoch; focused_ = input.focused;
        interruption_ = false; output.discontinuity = true; Fill(output);
        return output;
    }
private:
    using Kind = Application::InputEventKind;
    struct Contact final {
        std::uint64_t key = 0; Application::InputContactSnapshot snapshot{}; bool active = false;
    };
    bool Emit(Application::InputSnapshot& out, Application::InputEvent event) noexcept {
        if (out.events.count == out.events.values.size()) return false;
        if (eventSequence_ >= limits_.events) { closed_ = true; return false; }
        event.sequence = ++eventSequence_;
        out.events.values[out.events.count++] = event; return true;
    }
    bool ChangeEpoch(Application::InputSnapshot& out) noexcept {
        if (epoch_ >= limits_.epochs) { closed_ = true; return false; }
        ++epoch_;
        out.released |= held_;
        for (std::uint8_t i = 0; i < static_cast<std::uint8_t>(Application::InputButton::Count); ++i) {
            const auto button = static_cast<Application::InputButton>(i);
            if (!(held_ & Application::ToInputButtonMask(button))) continue;
            Application::InputEvent event{}; event.kind = Kind::ButtonUp; event.button = button; event.synthetic = true;
            if (!Emit(out, event)) return false;
        }
        for (auto& contact : contacts_) {
            if (!contact.active) continue;
            Application::InputEvent event{}; event.kind = Kind::ContactCancel; event.contact = contact.snapshot.id;
            event.x = contact.snapshot.x; event.y = contact.snapshot.y; event.synthetic = true;
            if (!Emit(out, event)) return false;
        }
        contacts_ = {}; held_ = 0; mouseComparable_ = mousePresent_ = false;
        lastSequence_ = lastObserved_ = lastSourceTime_ = 0;
        return true;
    }
    bool Activate(Contact& contact, std::uint64_t key, float x, float y) noexcept {
        if (!key || activation_ >= limits_.activations) { if(key) closed_ = true; return false; }
        contact = {}; contact.key = key; contact.active = true;
        contact.snapshot.id = {epoch_, ++activation_}; contact.snapshot.x = x; contact.snapshot.y = y;
        return true;
    }
    bool Apply(const DeviceEventBatch& input, Application::InputSnapshot& out) noexcept {
        capabilities_=input.capabilities;
        for (auto& contact : contacts_) { contact.snapshot.deltaX = contact.snapshot.deltaY = 0; }
        const bool newEpoch = input.sourceEpoch != sourceEpoch_ || input.focused != focused_ || interruption_;
        if (newEpoch) {
            const bool wasActive = epoch_ != 0;
            if (!ChangeEpoch(out)) return false;
            out.discontinuity = wasActive; sourceEpoch_ = input.sourceEpoch; focused_ = input.focused; interruption_ = false;
            if (focused_ && input.baselineTrustworthy) {
                constexpr auto validMask = (Application::InputButtonMask{1} << static_cast<unsigned>(Application::InputButton::Count)) - 1;
                if ((input.baselineHeld & ~validMask) || input.baselineContactCount > contacts_.size()) return false;
                held_ = input.baselineHeld;
                if (input.baselinePointerPresent) {
                    if (!std::isfinite(input.baselinePointerX) || !std::isfinite(input.baselinePointerY)) return false;
                    mouseX_ = input.baselinePointerX; mouseY_ = input.baselinePointerY; mousePresent_ = true;
                }
                for (std::size_t i = 0; i < input.baselineContactCount; ++i) {
                    const auto& baseline = input.baselineContacts[i];
                    if (!std::isfinite(baseline.x) || !std::isfinite(baseline.y)) return false;
                    for(std::size_t j=0;j<i;++j) if(input.baselineContacts[j].key==baseline.key) return false;
                    if (!Activate(contacts_[i], baseline.key, baseline.x, baseline.y)) return false;
                }
            }
        }
        if (!focused_) { Fill(out); return true; }
        for (std::size_t i = 0; i < input.count; ++i) {
            const auto& raw = input.values[i];
            if (!raw.sequence || raw.sequence <= lastSequence_ || raw.observedMicroseconds < lastObserved_ ||
                (raw.sourceMicroseconds && raw.sourceMicroseconds < lastSourceTime_) ||
                !std::isfinite(raw.x) || !std::isfinite(raw.y) || !std::isfinite(raw.scrollDelta)) return false;
            lastSequence_ = raw.sequence; lastObserved_ = raw.observedMicroseconds;
            if (raw.sourceMicroseconds) lastSourceTime_ = raw.sourceMicroseconds;
            Application::InputEvent event{}; event.kind = raw.kind; event.button = raw.button;
            event.x = raw.x; event.y = raw.y; event.observedMicroseconds = raw.observedMicroseconds;
            event.sourceMicroseconds = raw.sourceMicroseconds; event.scrollDelta = raw.scrollDelta;
            switch (raw.kind) {
            case Kind::ButtonDown: case Kind::ButtonUp: {
                const auto mask = Application::ToInputButtonMask(raw.button); if(!mask) return false;
                if (raw.kind == Kind::ButtonDown) { if(held_ & mask) continue; held_ |= mask; out.pressed |= mask; }
                else { if(!(held_ & mask)) continue; held_ &= ~mask; out.released |= mask; }
                break;
            }
            case Kind::PointerMove:
                if (mouseComparable_) { event.deltaX = raw.x - mouseX_; event.deltaY = raw.y - mouseY_; }
                if (!std::isfinite(event.deltaX) || !std::isfinite(event.deltaY)) return false;
                out.pointerDeltaX += event.deltaX; out.pointerDeltaY += event.deltaY;
                if(!std::isfinite(out.pointerDeltaX) || !std::isfinite(out.pointerDeltaY)) return false;
                mouseX_ = raw.x; mouseY_ = raw.y; mouseComparable_ = mousePresent_ = true; break;
            case Kind::Wheel:
                out.scrollDelta += raw.scrollDelta; if(!std::isfinite(out.scrollDelta)) return false; break;
            case Kind::ContactDown: case Kind::ContactMove: case Kind::ContactUp: case Kind::ContactCancel: {
                Contact* found = nullptr; Contact* empty = nullptr;
                for(auto& contact:contacts_) { if(contact.active && contact.key==raw.contactKey) found=&contact; if(!contact.active && !empty) empty=&contact; }
                if(raw.kind==Kind::ContactDown) {
                    if(found || !empty || !Activate(*empty,raw.contactKey,raw.x,raw.y)) return false;
                    found=empty;
                }
                if(!found) continue; // Unknown baseline: no invented activation from Move/Up.
                event.contact=found->snapshot.id;
                if(raw.kind==Kind::ContactMove) {
                    event.deltaX=raw.x-found->snapshot.x; event.deltaY=raw.y-found->snapshot.y;
                    found->snapshot.deltaX+=event.deltaX; found->snapshot.deltaY+=event.deltaY;
                    if(!std::isfinite(found->snapshot.deltaX) || !std::isfinite(found->snapshot.deltaY)) return false;
                }
                found->snapshot.x=raw.x; found->snapshot.y=raw.y;
                if(raw.kind==Kind::ContactUp || raw.kind==Kind::ContactCancel) found->active=false;
                break;
            }
            default: return false;
            }
            if (!Emit(out,event)) return false;
        }
        Fill(out); return true;
    }
    void Fill(Application::InputSnapshot& out) const noexcept {
        out.capabilities=capabilities_;
        out.inputEpoch=epoch_; out.focused=focused_; out.down=held_;
        out.pointerX=mouseX_; out.pointerY=mouseY_; out.pointerPresent=mousePresent_;
        out.contactCount=0;
        for(const auto& contact:contacts_) if(contact.active) out.contacts[out.contactCount++]=contact.snapshot;
    }
    InputAssemblyLimits limits_{};
    Application::InputCapabilities capabilities_{};
    std::array<Contact,Application::kInputContactCapacity> contacts_{};
    Application::InputButtonMask held_=0;
    std::uint64_t epoch_=0,sourceEpoch_=0,activation_=0,eventSequence_=0;
    std::uint64_t lastSequence_=0,lastObserved_=0,lastSourceTime_=0;
    float mouseX_=0,mouseY_=0;
    bool mouseComparable_=false,mousePresent_=false,focused_=false,interruption_=false,closed_=false;
};
} // namespace JetEngine::Launcher::Private
