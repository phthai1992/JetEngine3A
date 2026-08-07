# Contract: Game Instance (Play Session)

**Feature**: `004-core-lifecycle-architecture`
**Replaces**: the game-client contract in `Engine/Source/Runtime/EngineRuntime/Public/IGameRuntimeClient.h`

## Purpose

Define the single seat a game project implements: the play session. It brackets
every world the game opens and is the only place where state that must survive a
world change may be stored. This contract exposes no graphics device, frame, command
list, or presentation-surface type.

## Ownership and Lifetime

| Party | Owns | Lifetime |
|---|---|---|
| Engine session | The play session object | Created once during initialization, released during final teardown |
| Play session | Game state that must outlive a world | Survives every world transition within one engine session |
| World slot | The world | Created and destroyed repeatedly beneath one play session |

**The defining rule**: the play session survives the destruction of a world. Any
state that must outlive a level belongs here, never on the world.

## Required Operations

| Operation | When | Guarantees | Failure behavior |
|---|---|---|---|
| Initialize play session | Once, after engine services are available and before any world exists | Game-level state is ready | A failure prevents world opening and is followed by reverse-order cleanup of completed stages |
| Select the startup world | Once, immediately after initialization | Returns the descriptor of the first world to open | An unusable descriptor is a named startup failure |
| Populate a world | Once per world, while the world is in its created phase | Everything the world needs at open exists before begin-play | A failure destroys the partially populated world and reports a named stage; the play session stays alive |
| Close a world | Once per world, after end-play and before destruction | Game-side references to the world are dropped | Must be idempotent and safe after a partial open |
| Update | Optionally, once per accepted gameplay update, after the world tick | Game-level logic runs even when no world exists | Reports a named failure with severity; the host decides what to do |
| Shut down play session | Once, during final teardown, after the last world is destroyed | Game-level state is released | Must be idempotent |

## Removed From the Previous Contract

| Removed | Reason |
|---|---|
| Graphics device in the startup context | The game does not own GPU resources. Sample rendering moves behind engine-owned code |
| Render-frame callback | Rendering becomes an engine phase; the game contributes data, not commands |
| Surface-loaded and surface-unloading callbacks | Presentation-surface events are an engine concern; a game observes worlds, not surfaces |

A project implementing this contract can complete startup, world population,
updates, world teardown, and shutdown without including a single graphics header.
The existing public-contract compile target validates this mechanically.

## Ordering Guarantees the Game May Rely On

1. Play-session initialization completes before any world exists.
2. World population completes before begin-play is dispatched.
3. End-play is dispatched before the world-closing notification.
4. The world-closing notification is dispatched before the world is destroyed.
5. Play-session shutdown happens after the last world is destroyed.
6. A world transition does not recreate, notify, or restart the play session.
7. A presentation-surface change does not reach the game at all.
8. Every callback runs serially on the application main thread.

## Borrowing Rules

- The world reference passed to population and closing callbacks is valid **for that
  callback only**. It must not be retained.
- The frame-time value passed to the update callback is a value; the reference is
  valid for that callback only.
- The world descriptor returned by the game is copied by the engine.
- The engine reference available during play-session initialization is borrowed for
  the play session's whole life and must not be destroyed or retained beyond it.

## What a Game Must Not Do

- Create, destroy, or sequence a world.
- Assume a world exists at any particular moment; the current world may be null.
- Retain any reference received through a callback.
- Store state that must survive a world change on the world.
- Terminate the process, or drive shutdown directly.
