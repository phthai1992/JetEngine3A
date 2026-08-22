#pragma once

#include <cstdint>

namespace JetEngine::Application {

/// Engine-owned digital inputs supported by the initial application contract.
/// The private host translates foundation input identifiers to these values.
///
/// The set is deliberately fixed and deliberately small, and it names *devices*
/// rather than intentions: there is no `Jump` here, and there is no mapping
/// layer anywhere in the engine that would turn one into the other. Deciding
/// that `W` means "move forward" is a game decision made in the game's own
/// source (contract C14). The engine delivers the sample and interprets none of
/// it.
///
/// The size of the set is part of the pinned public shape, so adding a
/// fifteenth button is a deliberate change rather than a quiet one:
/// `Projects/Sandbox/Tests/SandboxPublicContractCompile.cpp` stops compiling if
/// `Count` moves.
enum class InputButton : std::uint8_t {
    Escape,
    Enter,
    Space,
    Left,
    Right,
    Up,
    Down,
    W,
    A,
    S,
    D,
    MouseLeft,
    MouseRight,
    MouseMiddle,
    Count
};

using InputButtonMask = std::uint64_t;

static_assert(static_cast<std::uint8_t>(InputButton::Count) <= 64,
              "InputButtonMask must hold every public input button");

[[nodiscard]] constexpr InputButtonMask ToInputButtonMask(InputButton button) noexcept
{
    const auto index = static_cast<std::uint8_t>(button);
    return index < static_cast<std::uint8_t>(InputButton::Count)
        ? (InputButtonMask{1} << index)
        : InputButtonMask{0};
}

/// Immutable-by-contract raw input state for one runtime tick.
///
/// # Who produces one, and when
///
/// Exactly one producer exists: the private host in
/// `Engine/Source/Programs/Launcher/Private/FoundationHost`, which assembles a
/// sample from a *poll* of current device state -- never from an event queue of
/// its own -- once for each frame in which it updates the session, and not at
/// all for a frame it skips (contract C1). The host owns what it produces and
/// hands it to `EngineRuntime::Tick`.
///
/// # Ownership, lifetime, and thread affinity
///
/// The session **copies** the supplied snapshot into storage it owns during
/// `FramePhase::Input`, before any game update of that frame, and every reader
/// in that frame is given that copy rather than the caller's argument
/// (contract C10). The committed copy is owned by the session for the session's
/// whole life and **borrowed** by every reader: a borrowed reference is valid
/// for the frame that committed it and must never be retained past it. Every
/// field is an engine-owned scalar, so the value is freely copyable and a
/// reader that needs it for longer simply copies it (contract C11).
///
/// Production, commitment, and consumption all happen on the frame thread. The
/// input path has no thread affinity of its own and performs no
/// synchronization; nothing here is safe to touch from another thread.
///
/// Before the session's first commitment the committed sample is the
/// default-constructed value below -- nothing held, no edges, zero deltas,
/// sequence zero -- and never uninitialized memory (contract C12).
///
/// # Edges are derived by the producer, not by the reader
///
/// `pressed` and `released` are computed by the host against the mask of *its
/// own* previous published sample, not against the foundation's previous-value
/// store, whose cadence differs from the host's whenever a frame is skipped
/// (contract C2). No reader ever has to retain a previous snapshot to answer
/// whether something was pressed. For any sample the three masks are consistent
/// by construction: `pressed` is what was not held before and is held now,
/// `released` is what was held before and is not held now, and a button pressed
/// and released inside one interval appears in **both** and in neither `down`
/// nor the next sample's `released` (contract C3).
///
/// A frame the host skips accumulates no edges. When sampling resumes the game
/// receives current state, never a replay of what happened while nothing was
/// watching (contract C9).
///
/// # Interruption and resume
///
/// Losing the drawable surface, being backgrounded, or losing focus makes the
/// host publish a sample reporting nothing held, a release edge for everything
/// that *was* held, and zero deltas -- so a game that latched on a press has an
/// edge to unlatch on, and nothing is ever left stuck down (contract C7).
///
/// The first sample after such an interruption is a **baseline**: it reports
/// what is genuinely held, emits **no** press edges, and carries zero deltas, so
/// a button the player never released does not appear to have been pressed
/// again. Ordinary derivation resumes on the sample after that (contract C8).
///
/// # A repeated sample is not a new one
///
/// If a frame runs on a sample the producer did not refresh, readers observe
/// that sample's values *and its sequence* unchanged. Nothing presents a repeat
/// as newer than it is, and no reader has to compare field values to tell the
/// two apart -- `sampleSequence` already answers it (contract C15).
struct InputSnapshot final {
    /// Starts at zero and advances by **exactly one** per published sample, in
    /// every build configuration, including samples the host deliberately
    /// zeroed and the sample an interruption publishes. It never repeats and
    /// never skips, so two samples carrying the same sequence *are* the same
    /// sample (contract C4).
    std::uint64_t sampleSequence{0};

    /// What is held at the instant this sample was taken.
    InputButtonMask down{0};

    /// Became held between the previous published sample and this one.
    InputButtonMask pressed{0};

    /// Stopped being held between the previous published sample and this one.
    /// Never shares a bit with `down` in the same sample.
    InputButtonMask released{0};

    /// Pointer position in **drawable-surface pixels**, top-left origin, x
    /// increasing right and y increasing down -- identically on both supported
    /// platforms, because it is what both produce natively and so no conversion
    /// is invented on either side. A position outside the surface is reported as
    /// measured and **never clamped**: clamping would invent a position the
    /// player is not pointing at and would destroy the fact that the pointer
    /// left the window (contract C5). A consumer wanting normalized coordinates
    /// converts from this.
    float pointerX{0.0F};
    float pointerY{0.0F};

    /// The difference against the previous sample's position, in the same
    /// pixels and the same orientation. Derived from consecutive positions
    /// rather than taken from any platform-supplied delta -- the phone's raw
    /// delta is written to zero every frame and never set, so the derived form
    /// is the only one that works on both platforms and the only one expressed
    /// in these pixels (research R4).
    ///
    /// Zero whenever there is no comparable predecessor: the first sample, the
    /// first sample after an interruption, and the first sample of a new touch
    /// (contract C6).
    float pointerDeltaX{0.0F};
    float pointerDeltaY{0.0F};

    /// A per-frame **direction**, not a distance: `+1` for a wheel step away
    /// from the user during this frame, `-1` toward, `0` for neither -- and `0`
    /// for both at once, which is the only honest reading of a contradiction.
    /// A game wanting a magnitude accumulates these itself (contract C5).
    float scrollDelta{0.0F};

    [[nodiscard]] constexpr bool IsDown(InputButton button) const noexcept
    {
        return (down & ToInputButtonMask(button)) != 0;
    }

    [[nodiscard]] constexpr bool WasPressed(InputButton button) const noexcept
    {
        return (pressed & ToInputButtonMask(button)) != 0;
    }

    [[nodiscard]] constexpr bool WasReleased(InputButton button) const noexcept
    {
        return (released & ToInputButtonMask(button)) != 0;
    }
};

} // namespace JetEngine::Application
