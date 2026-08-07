# GameFramework

- Status: planned -- gameplay semantics not yet implemented
- Layer: Framework
- Owns: gameplay semantics built on the Engine World contract: game mode, game state, controller, pawn, character
- Allowed dependencies: public Engine contracts (including `Engine/Source/Runtime/World`)
- Forbidden dependencies: The Forge, ForgeBackend, and project-specific gameplay

`World` -- its identity, lifecycle phase, accumulated time, object storage, and
deferred-release queue -- moved to engine ownership in
`Engine/Source/Runtime/World` under
[ADR-0007](../../../Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md),
so that `EngineRuntime` can sequence World transitions without Engine depending
on Framework. GameFramework depends downward on that public World contract and
builds gameplay rules on top of it; it owns no World container of its own.

This module currently has no build target: it holds no source until a future
feature adds game mode, controller, pawn, or character semantics on top of the
Engine World contract.
