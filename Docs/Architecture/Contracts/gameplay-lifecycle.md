# Managed gameplay lifecycle

Scope: L6 ordinary authoring, access and cleanup. Owner: GameFramework. Reviewed: 2026-11-07.
Authority: ADR-0024 through ADR-0026 in the [index](../Decisions/README.md).

[PlayObject](../../../Framework/Source/GameFramework/Public/PlayObject.h) has five
hooks: Prepare, Start, Update(deltaSeconds), Stop(reason), Release. Constructors
have no identity/gameplay authority. Explicit ClassInfo/codec registration supplies
types and validated settings without reflection. Entered Prepare pairs with Release;
successful Start pairs with Stop. Attempts latch before entry and never replay.
All reverse Stop passes precede any reverse Release pass. Callback-created members
wait for a later cohort. Native destructors deliver no author hooks.

PlayGame holds session state; PlayWorld/PlayLevel expose checked access to the one
native World and its groups. PlayObjectRef holds inert qualified identity.
Compatible Ready Find alone yields a move-only checked borrow. Same-World Pending,
Ending or Expired observations succeed without a borrow; incompatible live types
and malformed/foreign references reject. Use revalidates; retain no supplied T&.

Input/borrow/manager access inherits the outer callback epoch and narrowest
candidate/cleanup ceiling. Removal immediately marks Ending, invalidates ordinary
access and fixes the first ending cause; cleanup waits until author stacks unwind.
Stop has restricted cached/inspection/removal access; Release grants no World
commands. Saved normal views cannot bypass these ceilings. Wrong-thread checks
precede mutable provider reads in every build.

The application source singly owns a fixed validation arena across sessions.
Views borrow it, pin nothing and reject closed bindings while it lives; supported
use ends when that root is destroyed. Clear provider pointers before generation
reuse; retire saturated epochs/slots with terminal cleanup reserves. No RC, TLS,
global current World or second simulation owner exists.

The private adapter contains exceptions and separates callback result from
releaseReady. Safe author errors remain reported after teardown; unsafe cleanup
retains native/provider/World owners and blocks tick, extraction, replacement,
flush and DestroyAll until explicit certified drain. Failed object updates can
end that object while eligible peers continue; failed game dispatch cannot publish
a new frame. SessionEnded covers shutdown/reset without invented host provenance.

Defaults: 2048 objects/pending, 4096 commands, 128 types, 64 visual tuples,
64 KiB/object, 8 MiB native object requests and 4 MiB Framework metadata. Requested
bytes exclude nested game allocations/allocator overhead. The fixed 64-slot/64-KiB
arena and unique 4 MiB plan pool have distinct ownership. See
[Level management](level-management.md), [module source/tests](../../../Framework/Source/GameFramework/README.md)
and [error conventions](errors-and-numerics.md).
