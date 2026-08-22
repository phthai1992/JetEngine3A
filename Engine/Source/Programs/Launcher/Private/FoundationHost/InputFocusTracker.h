#pragma once

#include <cstdint>

namespace JetEngine::Launcher::Private {

// Turns the foundation's per-frame focus *level* into the *transition* the host
// acts on.
//
// **Why this exists at all.** Contract C7 names three interruption triggers:
// losing the drawable surface, being backgrounded, and losing focus. The first
// two arrive at `IApp::Unload`, which the host already treats as an
// interruption. The third arrives nowhere: the pinned foundation's
// `WindowsWindow.cpp` handles `WM_KILLFOCUS` by assigning
// `mSettings.mFocused` and nothing else -- it schedules no reload -- and
// `WindowsInput.cpp` has no focus handling at all, so its own value array keeps
// the last key state and the run loop keeps calling `IApp::Update` for as long
// as the window is not minimized. Hold a movement key, alt-tab away, release it
// in the other application, and the poll keeps reporting that key held for the
// whole excursion. The host therefore has to notice focus itself, and the flag
// is the only thing the foundation gives it to notice with.
//
// **Level in, transition out.** The foundation reports a level every frame and
// the interruption must be published once per excursion rather than once per
// frame of it, so the level is compared against the one this object retained
// and only the change is reported. It starts **focused**, matching the
// foundation's own `IApp::Settings::mFocused` default, so an ordinary run does
// not open with a fabricated interruption.
//
// **Ownership and affinity.** One of these lives on the long-lived private host
// object beside the input source and the assembler, so it survives the
// device-reset Exit->Init cycle that host deliberately survives. It is plain
// state with no synchronization, driven exclusively from the frame thread
// (FR-007, contract C11). It carries no foundation type: the caller passes the
// flag as a plain `bool`, which is what keeps the rule testable with no window
// attached (contract C13).
class InputFocusTracker final {
public:
    // What changed about focus this frame.
    //
    // `Lost` is the frame the host publishes the interruption on. For as long
    // as `Unchanged` follows it -- see IsFocused -- the host keeps publishing
    // interruption samples instead of polling, because the poll is reporting
    // state the player is no longer producing. `Regained` is the frame the host
    // starts believing the device again; the assembler is already in its
    // baseline state by then, so the first sample back adopts what is genuinely
    // held and emits no press edge (contract C8).
    enum class Transition : std::uint8_t { Unchanged, Lost, Regained };

    InputFocusTracker() = default;

    InputFocusTracker(const InputFocusTracker&) = delete;
    InputFocusTracker& operator=(const InputFocusTracker&) = delete;

    // Records this frame's focus flag and reports what changed.
    [[nodiscard]] Transition Observe(bool focused) noexcept {
        const bool previous = focused_;
        focused_ = focused;
        if (previous == focused) { return Transition::Unchanged; }
        return focused ? Transition::Regained : Transition::Lost;
    }

    // Whether the application currently has focus, as of the last Observe.
    [[nodiscard]] bool IsFocused() const noexcept { return focused_; }

private:
    bool focused_ = true;
};

} // namespace JetEngine::Launcher::Private
