# Launcher

The Windows launcher selects the fixed Sandbox project and keeps all The Forge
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
