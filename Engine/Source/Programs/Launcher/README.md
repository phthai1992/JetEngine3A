# Launcher

The Windows and Android launcher paths select a project through generated composition and keep all The Forge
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
window descriptor and the selected game factory without putting project selection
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

NativeInputAdapter owns private Windows/Android SDK subscriptions under ADR0019.
Windows SetWindowSubclass receives keyboard scan codes and mouse messages and
always calls DefSubclassProc. Android chains the public native-app-glue
onInputEvent/onAppCmd handlers, copying events before calling the prior handler
once. It does not own userData or read/finish AInputQueue events. A thin Android
entry borrows android_app and delegates to the public RUN_APPLICATION_MAIN
macro; The Forge still owns host/window/loop initialization and shutdown.
Detach before game/session destruction; reattach on Init after device reset.
Fixed collection supports 256 events and ten contacts with explicit loss.
Windows can reconcile a current baseline without synthetic presses; Android
reports no complete baseline and waits for new Down transitions. Source clocks
and host observation clocks remain separate. No fork/private Forge input API
or additional native event loop is required.

InputSampleAssembler's ordered path uses fixed arrays and issues engine epochs,
contact identities and ordered batches. It preserves collapsed edges, separates
touch from mouse, cancels on transport/timestamp/capacity loss, and adopts only
trustworthy baselines. Unknown baselines stay neutral until new transitions.
Interruption is queued for the next real Input phase; Unload never ticks the
game. Capture mode still drains the source while suppressing gameplay input.
Historical poll-transform helpers remain only for predecessor unit comparisons.

Developer input tracing is opt-in: JETENGINE_INPUT_TRACE=1 on desktop or
`debug.jetengine.input_trace=1` on Android Debug. Source, translated, committed
and game-authored consumer records correlate by sequence/epoch. The explicit
negative control JETENGINE_INPUT_DROP=1 / `debug.jetengine.input_drop=1` discards
translated input after recording the actual source. Release contains neither
Android diagnostic property nor these trace markers. Test scripts restore
properties/environment and bind evidence to actual artifacts/devices.
## Accepted target and implementation status

Implemented byte path: one private CookedByteReadWorker, owner-bound/generation
checked tickets, bounded request count and alignment-rounded chunk reservations,
fixed metadata charged to its CPU allowance, terminal acknowledgement before
Release, and cancel/join/restart on host/session teardown. Ready buffers remain
source-owned. Queue completion allocates no second payload pool. Stream reads
use request-local FileStream values through the exact read-only IFileSystem role;
the worker never holds World/game pointers or executes gameplay callbacks.
The host reads a small staged manifest range as IO readiness evidence before GPU
initialization and stops/joins IO after session users quiesce. Typed Asset policy
and the general session service are separate later tasks.

Thread-safety evidence: NDK r21e public android/asset_manager.h explicitly permits
sharing AAssetManager across threads and forbids sharing AAsset streams. The
adapter's streams are local to one worker operation; fixed resource mounts are
established before starting that worker. The pinned Windows file IO likewise
uses request-local stream state. Owning tests cover delayed cancellation,
acknowledgement, independent caps, foreign/stale tickets and wrong-thread calls.

The executable boundary gate now reserves byte reads to the exact private
`FoundationHost/CookedContentByteSource.cpp/.h` role, through public IFileSystem
with `RD_OTHER_FILES` and literal `FM_READ`. Fixtures reject write/append modes,
byte IO in another host role and native stream types in public headers. The
adapter and worker now implement that role; fixture acceptance and native IO
acceptance remain separate evidence.

Project.psd1 selects the game factory, title, application identity and typed
startup content. GenerateProjectComposition.ps1 emits target-local composition
under Intermediate; both project executables use the same Launcher sources.
Android BuildJetEngineAndroid.ps1 accepts -Project Sandbox or ContentValidation.
Stored .jec files and the manifest are staged to Cooked on both platforms.
EngineRuntime receives bytes and selected content before the game initializes;
game-owned payloads release at World close. The isolated legacy bootstrap
fallback remains until final content cleanup; production input uses events.

Authority: Constitution4.0.0 and accepted ADR0012–0018; [migration and PC/Android gates](../../../../specs/010-architecture-remediation/plan.md). Source/tests/owning docs must co-land in each contribution; later audits cannot defer the first contract update.

Windows physical-key refinement (ADR0020): register only the previously unowned
keyboard collection for the borrowed HWND, inspect ownership before acquisition,
copy RAWKEYBOARD on WM_INPUT and suppress legacy-key duplicates. The Forge's
mouse registration is unchanged. Teardown never removes a newer keyboard owner.
Actual native traces showed the desktop text utility rewriting injected W into
VK_PACKET before raw delivery; the OS production harness uses Space for keyboard
focus/release and a mouse drag for game-effect correlation. It does not disable
or mutate the user's input utility. This does not claim IME text support.

Android Debug forwards opaque game diagnostics synchronously as
JetEngineGameDiagnostic JSON through the existing borrowed observer. No project
stage is interpreted by Launcher, no event history is retained, and phase is
empty because this narrow observer does not supply that metadata. Release
excludes the observer log strings. The surface validator selects the game-owned
marker record and compares it before/after actual OS surface recreation.

The MuMu surface harness moves only the selected app's root task temporarily to
display0 so Home actually backgrounds it, then restores its prior display in
finally. It requires the exact native term-window marker and same-process,
session/World-preserving recreation; timing alone cannot pass.

Native interruption hardening: Android discards source timestamps older than
session attachment or the last observed interruption before changing button or
contact state. Focus regain preserves that interruption boundary rather than
dropping valid newly queued Down events. Windows owns pointer capture only when
it acquired it for a mouse drag, releases it on the last Up/teardown, and treats
unexpected capture loss as a pointer interruption. Its intentional release does
not clear the completed short-click batch.

Production composition is generated from Project.psd1 and native cooker output.
There is no fallback project include/factory in Launcher. Runtime owns the Asset
service; Launcher lends the bounded read-only byte worker and selected immutable
content/shader descriptors for the whole session. Teardown drains before worker
destruction. Generic resource diagnostics carry the unchanged profile hash and
actual CPU/IO/GPU counters; opaque game diagnostics are forwarded without stage
interpretation. Development-only lifecycle actions exercise actual World
replacement and same-process session reset; Release contains no such controls.

Automation capture waits for a fully resident submitted frame: the previous
frame's rendered item count must equal its nonempty extracted count. A clear-only
loading frame cannot satisfy first-content timing or trigger a screenshot.
EngineRuntime exposes the counts as read-only diagnostics. This preserves cold
asynchronous loading while making finite capture runs observe actual content.

<!-- module-contract-v1 -->
## Module ownership

Launcher owns composition and private host/input/read-only-byte adapters; The Forge owns the window and outer loop.

## Module contract

The owning [contract source](Private/FoundationHost/NativeInputAdapter.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Input acquisition failure, IO admission pressure and sink failure remain explicit. Lost required diagnostics make lifecycle evidence Inconclusive.

## Module compatibility

The upstream pin is untouched. Full acceptance markers have bounded host storage; the legacy events array remains and critical/counter export fields are additive. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0019-use-private-native-input-adapters.md).

## Bounded evidence export (ADR0023)

The host keeps at most1024 critical plus256 ordinary lifecycle events,448 complete
512-byte-bounded game witness messages and1024 copied Core critical records.
Tick/RenderFrame success records are ordinary; failures and lifecycle remain
critical. Full witness messages arrive on the existing observer seat with phase
explicitly unavailable, preserving fields needed by resize/input/content oracles.
Core's compact ordinary projection is never substituted for a full witness.

The combined Core/host record storage, two256 KiB export blocks, staging and
metadata have a compile-time2 MiB bound. Loss counters and Core critical records
are additive JSON fields. Host interval loss is Inconclusive and validators reject
it. Export runs outside collection and commits a pending report only after sink
flush/close succeeds; a failed partial file is not a successful final report.

## T098 opt-in frame measurement

JETENGINE_P2_PROFILE=1 (Windows) or debug.jetengine.p2_profile=1 (Android) enables
fixed-size ten-second histograms. Frame p95/p99 describe Draw callback cadence;
callback wall sums Update/Draw and includes waits, so it is only a conservative
upper bound on CPU work. Buckets have0.5 ms width; overflow reports -1 with a tail
counter instead of a fabricated finite percentile. This does not measure scanout.
Tests/Validation/run-p2-live.ps1 binds the actual executable/APK hash, PID,
resident129+ oracle, process RSS and both native frame/GPU streams to one run.

## Feature012 source reservation and immutable boot seam

Bootstrap owns the selected application source across session resets and exposes
its lower-owned resource/boot values. The checked boot-factory overload preserves
output on failed/null/throwing creation. The host subtracts an admitted source plan
reservation (at most 4 MiB) from the existing Asset remainder: optional content
sources leave PC/Android 156/56 MiB minus byte-adapter metadata, while legacy zero
reservation leaves 160/60 MiB. Invalid/oversized reservations reject unchanged
limits. No profile default is raised and no parser/source-write role is added to
FoundationHost. Startup file selection and new-profile packaging remain later work.
