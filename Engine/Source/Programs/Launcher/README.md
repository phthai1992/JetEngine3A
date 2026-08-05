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
