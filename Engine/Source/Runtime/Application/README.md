# Application

Owns engine-only application launch/reload values and input values. It has no
World, game, graphics or foundation dependency. Device-to-gameplay interpretation
belongs to each game.

Input contract version2 adds fixed storage for256 ordered events and10 active
contact lifetimes. InputSnapshot retains the fourteen physical buttons and
mouse fields, then carries an input epoch, discontinuity flag, independent touch
contacts and its ordered InputEventBatch. Contact IDs are issued by the host;
no native contact ID or foundation enum escapes the private source. Snapshot
storage remains trivial/copyable and bounded to24KiB by compile consumers.
The historical56-byte shape is superseded by accepted ADR0014.

A real runtime tick copies the entire snapshot and batch into session storage
before game update. Readers borrow that immutable copy for the tick or copy it.
Sample sequence and simulation tick differ; zero scaled simulation time still
allows input commitment. Reusing a supplied sample preserves its sequence.

Pressed/released are unions of observed edges. Down/Up leaves down clear and
sets both edges; Down/Up/Down can also leave down set. Active contact snapshots
contain final positions and same-activation deltas. Ended lifetimes remain in
the ordered batch. Touch does not set mouse buttons or mouse position/delta.
Coordinates use drawable pixels, top-left origin, x right/y down. Source and
observation microseconds remain separate; source0 means unavailable. Synthetic
cancellation is explicitly marked and does not claim a source timestamp.

Interruption queues releases/cancels for the next actual tick. It never invents
a gameplay tick from an unload callback. Loss, capacity violation or regressed
timestamps discard partial input, change epoch, neutralize state and clear delta
history. Only a trustworthy baseline can adopt held state without presses;
otherwise new observed transitions establish state. Old source epochs are
ignored. Sequence/epoch/activation exhaustion closes the source before reuse.

Capabilities explicitly distinguish keyboard, mouse, touch, source timestamps
and a reconciled focus baseline. Missing channels are not fabricated samples.
The private host acquires events through native SDK adapters (ADR0019) using
an unchanged upstream host. No held-state poll is used to reconstruct edges.
Windows advertises observation timing and a reconciled focus baseline; Android
also advertises native source timing and explicitly lacks a complete focus
baseline. Production evidence must match these adapters and the upstream pin;
older fork-based results do not certify this source.

<!-- module-contract-v1 -->
## Module ownership

Application owns value-only time and normalized input contracts; platform acquisition and game mapping are separate owners.

## Module contract

The owning [contract source](Public/InputSnapshot.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

These value types do not perform IO. Producers expose overflow/discontinuity; EngineRuntime rejects unusable time before changing committed state.

## Module compatibility

No native window, key or contact identifier enters these values. Ordered edges, epochs and contact baselines keep their accepted meaning. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0014-normalize-input-events-for-pc-and-android.md).
