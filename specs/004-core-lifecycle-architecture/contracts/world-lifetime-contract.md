# Contract: World Lifetime

**Feature**: `004-core-lifecycle-architecture`

## Purpose

Define the world as an engine-owned object with an explicit lifecycle phase, and
define the transition protocol that replaces one world with another while the play
session continues. This contract contains no gameplay semantics: no game mode,
controller, pawn, camera, or game rule.

## Participants and Ownership

| Participant | Owns | Must not own |
|---|---|---|
| World slot (engine-private) | The current world, at most one pending request, and the world generation counter | Game rules, world content, the decision of which world to open |
| World | Its identity, phase, accumulated time, object storage, and pending-release queue | Game mode, controller, pawn, camera, or any game rule |
| Play session | Which world to open, and the content populated into it | World creation, destruction, phase transitions, ordering |

The world container is an Engine module. Framework gameplay semantics are built on
top of it and depend downward on its public contract.

## Phases

```text
Created -> Playing -> EndingPlay -> Destroyed
```

| Phase | Permits | Forbids |
|---|---|---|
| `Created` | Population by the play session | Tick, release, extraction |
| `Playing` | Tick, release requests, extraction | Population as part of world opening |
| `EndingPlay` | Ordered cleanup only | Anything new |
| `Destroyed` | Nothing; the reference is invalid | All access |

A world never returns to an earlier phase. Reopening produces a new world with a new
identity and a new generation.

## Ordering Guarantees

1. **Begin-play happens after everything exists.** The engine dispatches begin-play
   only after the play session has finished populating the world. Nothing is
   populated as part of world opening after begin-play is dispatched.
2. **End-play happens before anything is released.** No world-owned object is
   released until end-play has been dispatched.
3. **Release is deferred.** A release requested at any time during gameplay takes
   effect in the same frame's deferred-release phase, never at the point of request.
4. **Double release is safe.** Requesting release of something already released in
   the same frame is a no-op, not a failure.

## Transition Protocol

Applied entirely within one transition phase, in this order:

```text
1. End play on the current world, if any
2. Notify the play session that the world is closing
3. Destroy the world; the current world becomes null
4. Create the replacement; advance the world generation
5. Ask the play session to populate it
6. Begin play
```

**The play session object is not touched by any of the six steps.** That is the
property this contract exists to guarantee.

### Request semantics

- A request records intent; it never transitions immediately.
- At most one transition is applied per frame.
- A second request recorded in the same frame replaces the pending one and is
  reported. Requests are not queued into a chain.
- A request recorded during shutdown is rejected; shutdown wins.

### Failure

| Failing step | Resulting state |
|---|---|
| 4 (create) | No world; session initialized; play session alive; named failure reported |
| 5 (populate) | No world; the partially populated world is destroyed; play session alive; named failure reported |
| 6 (begin play) | No world; the world is ended and destroyed; play session alive; named failure reported |

The engine does not retry and does not restore the previous world — that world has
already ended play and been destroyed by step 3. Choosing what happens next belongs
to the host.

## Identity and Generation

| Value | Behavior |
|---|---|
| World identity | Assigned at creation, immutable, distinct per world |
| World generation | Advances once per **successful** open. Never advances for a failed open, a surface change, or a pause |

Neither value is affected by a presentation-surface change. A surface replacement
preserves both, along with the play session identity — this is what the Android
surface-recreation validation asserts.

## Lifetime and Borrowing

- The world is owned by the world slot. The play session never owns it.
- Every world reference handed to a play-session callback is borrowed **for that
  callback only** and must not be retained.
- The world descriptor is a value, copied at request time.
- Between worlds, and before the first open, the current world is null. Callers must
  handle null rather than treating it as an error state.

## Threading

Single-threaded. Creation, population, phase transitions, tick, release, and
destruction all execute serially on the application main thread.
