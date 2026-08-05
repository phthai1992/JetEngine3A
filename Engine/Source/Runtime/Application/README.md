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
