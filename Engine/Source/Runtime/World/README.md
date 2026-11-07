# World

Scope: implemented module contract. Owner: World. Reviewed: 2026-11-07.

World owns 12-byte EntityId slots, implicit transforms, guarded parent links, sorted
active/drawable indices and technical Level membership. Reads copy out. Release detaches
surviving children keeping local placement and retires saturated generations.

Placement composes parent-first; dirty capture/apply checks World/revision and is
bounded to 4 MiB. The owner fences every capture before replacement. The fixed 16-group
table maps full World/Level generations; cross-Level parenting rejects.

Slot zero is the persistent compatibility root. Publication, Level visibility and member
drawable state independently gate extraction. QueueLevelVisible commits at
WorldTransition after callbacks unwind.

Gameplay vocabulary stays above World; no component model or World:Object inheritance.

EntityId carries World tag, slot index and generation, with no lifetime. Resolution
checks foreign World before indexing, then bounds/aliveness/generation. A new slot
starts at generation one; release advances it. Saturation retires rather than wraps.
Creation is permitted in Created/Playing and rejects once EndingPlay begins.
DestroyEntity queues a live entity until DeferredRelease; duplicate requests are
idempotent, and stale/foreign IDs mutate nothing.

Every entity owns local placement and a cached world matrix initialized to identity.
SetParent requires live distinct participants and rejects ancestor cycles without
changing relationships. Dirty ancestors invalidate descendants; settlement computes
parent world * child local. Surviving children detach keeping local placement.
Operations have owner-thread affinity and return copied values, never storage borrows.

Detailed behavior: [maintained contract](../../../../Docs/Architecture/Contracts/level-management.md).

## Module ownership

World owns entity slots, placement hierarchy, drawable selection and captured settlement data; gameplay vocabulary stays above World.

## Module contract

The owning [contract source](Public/World.h) defines the callable surface and lifetime.

## Module errors

Invalid EntityId operations reject. Stale settlement apply returns Cancelled; capture admission returns CapacityExceeded without partial publication.

## Module compatibility

EntityId remains 12 bytes and public reads copy out. Captured work is move-only, compact
over live rows and bounded to 4 MiB; no ECS or World:Object stage 3 is introduced.
Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0021-schedule-private-work-with-owner-thread-apply.md).

## Accepted component support target (implementation pending)

[ADR-0027](../../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
keeps components above World. A checked owner-thread technical reparent operation
will preserve local TRS for KeepLocal; KeepWorld uses settled apply-time matrices
and rejects invalid/ill-conditioned parents or nonrepresentable shear unchanged.
Existing SetParent behavior remains. The owner fences captured work; unexpected
outstanding capture rejects. @root borrows an existing Entity, ordinary scene
members own Entities, behavior members need none. EntityId/layout, capture budget
and extraction ownership remain; no Framework dependency or World:Object stage 3.
