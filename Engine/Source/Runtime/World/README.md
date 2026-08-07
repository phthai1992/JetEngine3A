# World

- Status: implemented for the core lifecycle milestone (004-core-lifecycle-architecture)
- Layer: Engine
- Owns: `WorldId`, `WorldGeneration`, `WorldDesc`, the `World` container, `WorldPhase` (`Created`, `Playing`, `EndingPlay`, `Destroyed`), accumulated World time, and the deferred-release queue
- Allowed dependencies: `Core`; `Application` (for the `FrameTime` value type only — see note below)
- Forbidden dependencies: `Framework`, `Projects`, `EngineRuntime`, `GraphicsRHI`, any graphics/rendering type, and gameplay semantics (game mode, game state, controller, pawn, character, camera)

This module owns World identity, lifecycle phase, accumulated time, object
storage, and dispatch only. Gameplay semantics built on top of a World —
game mode, game state, controller, pawn, character — remain in
`Framework/Source/GameFramework`, which depends downward on this module's
public contract per
[ADR-0007](../../../../Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md).

`World::Tick` takes `Application::FrameTime` by const reference, per the
contract in `08-core-lifecycle-design.md`. `FrameTime` is a dependency-free
value type (`<cstdint>` only), and `Application` has no dependency on `World`,
so this edge does not create a cycle and does not pull any host, window, or
graphics concept into `World`.

`BeginPlay`, `Tick`, `FlushPendingRelease`, and `EndPlay` are reachable only
by the engine (`EngineRuntime`'s `WorldContext`, the sole friend besides a
narrow test-only access point used by `World/Tests/WorldLifetimeTests.cpp`),
never by Framework or by a game implementation. Construction itself is
public — `WorldContext` is the only production caller, but this keeps `World`
directly unit-testable without a friend grant. A World is created or
destroyed only in the engine's transition frame phase; a World-owned object
is released only in the release frame phase. See
`Docs/Architecture/08-core-lifecycle-design.md` and
`Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md` for the full
design and the ADR that authorizes this module.
