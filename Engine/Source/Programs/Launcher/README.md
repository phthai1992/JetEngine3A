# Launcher

The Windows and Android launcher paths select the fixed Sandbox project and keep all The Forge
application adaptation private beneath `Private/FoundationHost`. `JetEngineApp`
is the sole production entry, owns the long-lived automation/reset state and the
current `EngineRuntime`, and translates initial load, resize, shutdown, and device
reset callbacks into engine-owned types.

Normal resize replaces only surface-dependent resources and preserves the current
World. A full unload calls `BeginShutdown`, releases the surface, then `Exit`
finalizes the session. A foundation device reset completes that old session before
`Init/Load` constructs a fresh session and World. Startup failures use named
runtime injection seams and idempotent partial cleanup. All host/runtime callbacks
execute on the application main thread.

`LauncherProjectBootstrap` is the executable composition root: it supplies the
window descriptor and the Sandbox game factory without putting project selection
inside reusable `EngineRuntime`. Automation command parsing and persistent reset
state are compiled only in `Automation|x64`. Lifecycle report storage exists in
Debug and Automation; Release contains neither recorder nor JSON-writing path.

On Android, the generated package launches the upstream
`com.forge.unittest.ForgeBaseActivity`; JetEngine owns no Java/Kotlin Activity or
Java-side engine/game logic. `JetEngineApp` remains the single production native
entry. It creates graphics without a window in `Init`, binds the foundation-owned
current window in `Load`, and clears the non-owning backend binding only after
surface unload.

Android `RELOAD_TYPE_ALL` associated with native-window termination maps to
`SurfaceRecreated`, not shutdown. The runtime, Sandbox client, World, and session
generation survive while the surface generation advances after the later
successful load. Update/Draw are guarded by the host's committed drawable state.
Final `Exit` performs the one effective session shutdown whether a surface is
loaded, already absent, or initialization previously failed.

All foundation callbacks and backend/runtime operations stay on the foundation
application thread. Machine-readable Android evidence is emitted independently of
desktop file diagnostics as one `JetEngineLifecycle ` prefix plus compact schema-1
JSON line. The allowed stages, reasons, outcomes, generation rules, and canonical
initial/recreation/shutdown sequences are closed by the Android lifecycle
contract.

## The host as the input producer

The private host is the only producer of `Application::InputSnapshot` in the
repository, and it is a production role rather than a test seam:
`ForgeInputSource` registers an authored binding table with the foundation and
polls it into a plain `DeviceReading`, `InputSampleAssembler` turns consecutive
readings into published samples, and `InputFocusTracker` turns the foundation's
per-frame focus level into the transition the host acts on. All three live in
`Private/FoundationHost` and none is visible above it.

**Containment.** Every foundation input call is inside that directory.
`ForgeInputSource.h` includes only the foundation's *interface* header
(`Common_3/OS/Interfaces/IInput.h`); `Common_3/OS/Input/InputCommon.h`, which
carries the concrete device enumerators, is deliberately not included and must
never be. Device inputs are named by **string** and resolved through the
foundation's own name table, so no foundation type, device identifier, or
platform enumeration reaches any public JetEngine contract. The only type that
leaves `ForgeInputSource` is `DeviceReading`, which carries no foundation type
at all -- which is what lets every rule the feature is judged on live in the
pure assembler beside it and be tested headless.
`Tests/Architecture/verify-foundation-boundary.ps1` enforces the containment.

An unresolvable binding name is silent outside a debug build -- it reads a
constant zero -- so `Register()` returns the number of names that resolved and
the host records it in the lifecycle report as `Input.Bindings`. The table is
registered from `Init` on every session, because the foundation clears its
custom-binding table on every `platformInitInput`, including the device-reset
cycle this host survives.

**Rules the host owns, and the engine does not.** Polling once per updated frame
and never running an event queue of its own; deriving `pressed`/`released`
against the host's *own* previous published sample rather than the foundation's
previous-value store; advancing `sampleSequence` by exactly one per published
sample; deriving the pointer delta from consecutive positions rather than from
any platform-supplied delta, which the phone zeroes every frame; publishing a
release-everything sample on an interruption and a no-press baseline on the
first sample after it. All of it is frame-thread only.

**The three interruption triggers, and where each arrives.** Losing the drawable
surface and being backgrounded both arrive at `IApp::Unload`, which the host
classifies and answers with `PublishInputInterruption`. Losing focus arrives
nowhere: the pinned foundation handles `WM_KILLFOCUS` by assigning
`mSettings.mFocused` and scheduling no reload, and its Windows input layer has no
focus handling at all, so its value array keeps the last key state while the run
loop keeps calling `IApp::Update`. `JetEngineApp::Update` therefore reads that
flag through `InputFocusTracker` and, for **every** frame focus is gone, makes
that frame's sample an interruption instead of a poll. Publishing one release and
then resuming the poll would not be enough: the player's key-up goes to whatever
they alt-tabbed to, so the next poll would report the key held again. Repeating
the interruption also leaves the assembler in its baseline state, so the first
sample after focus returns adopts what is genuinely held and emits no press edge.
The transition is recorded once per excursion as `Input.Interrupt` with reason
`FocusLost`.

One consequence the foundation puts out of reach: if the player releases a key
while the application is unfocused, the platform layer never learns of it, so the
first sample after focus returns reports that key as still held. It is adopted as
a baseline rather than as a press, and it clears on the next key-up the
application does receive. Closing it needs a focus reset in the platform input
layer, which is a foundation change.

While the automation **capture** option is enabled at runtime the device is not
polled at all and a zeroed reading is published instead, so a stray mouse
movement cannot change a captured frame. The gate is on the runtime option, not
on the build configuration: an Automation build that is not capturing keeps
exercising the real device path, and the sample is still assembled and the
sequence still advances either way.
