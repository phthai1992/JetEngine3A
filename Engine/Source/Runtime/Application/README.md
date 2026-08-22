# Application

- Status: implemented lifecycle vocabulary
- Layer: Engine
- Owns: process lifecycle, window lifecycle, event pump, and raw input boundary
- Allowed dependencies: `Core`, `Platform`
- Forbidden dependencies: gameplay World, Actor, GameMode, and project code

`ReloadReason` is an engine-owned value copied into runtime surface callbacks. It
contains no foundation or platform-native types. `InitialLoad`, `Resize`, and
`RenderTargetChange` describe existing presentation transitions;
`SurfaceRecreated` destroys and recreates all window-dependent presentation state
while preserving the initialized runtime/game/World session; `Shutdown` ends that
session.

Application contracts do not own a native window. Platform hosts own or borrow
their window and adapt its lifetime privately. Callers must complete unload before
the window becomes invalid and must not tick or render between surface unload and
the next successful load. All lifecycle calls are application-thread-affine;
startup failure and final shutdown use idempotent reverse-order cleanup.

## `InputSnapshot` -- the raw input contract

`InputSnapshot` is the whole of the input vocabulary this layer owns: one
plain value carrying what is held, what was pressed and released since the last
sample, where the pointer is and how far it moved, and which way the wheel
turned. It names *devices*, never intentions. There is no action, binding,
mapping, or configuration mechanism anywhere in the engine, and there is
deliberately none planned here -- deciding that `W` means "move forward" is a
game decision made in the game's own source.

**Ownership and lifetime.** The value is produced by the private host beneath
`Programs/Launcher/Private/FoundationHost`, which owns what it produces and
hands it to `EngineRuntime::Tick`. The session then copies it into storage it
owns and lends that copy, as a const reference, to readers for the duration of
the committing frame only. Every field is an engine-owned scalar, so a copy is
independent and a reader needing the value for longer simply copies it. Nothing
retains the reference past the frame.

**Thread affinity.** Production, commitment, and consumption all happen on the
frame thread. The input path has no thread affinity of its own and performs no
synchronization.

**Shape.** The struct's size and field types are pinned by `static_assert` in
`Projects/Sandbox/Tests/SandboxPublicContractCompile.cpp`, so widening the
public snapshot is a deliberate, failing change rather than a silent one. It
contains no foundation type, no device identifier, and no platform enumeration;
the header carrying the foundation's device enumerators is not reachable from
any JetEngine module. The header itself states the units, the origin, the edge
rules, the interruption and resume rules, and the borrow terms in full.
