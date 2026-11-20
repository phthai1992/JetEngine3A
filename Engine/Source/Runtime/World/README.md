# World

Scope: implemented module contract. Owner: World. Reviewed: 2026-11-12.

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

## Checked technical reparent (T048–T058)

`TryReparent(child,parent,ReparentRule)` is a synchronous owner-thread operation
authorized by ADR-0027. An exactly empty parent detaches. KeepLocal preserves the
exact local TRS. KeepWorld settles current placement through the existing bounded
capture/prepare/apply path before computing inverse(parent world) * child world.
Unexpected outstanding capture rejects InvalidTransition; capture admission or
allocation failure reports CapacityExceeded before changing logical placement.

KeepWorld uses binary64 partial-pivot inversion and the linear infinity-norm
reciprocal condition > 2^-17, excluding translation. Nonzero column pairs require
absolute normalized dot <= 2^-16; only exactly zero lengths are missing axes.
Reflection goes on the largest scale axis (X/Y/Z ties); missing axes use a
deterministic least-aligned coordinate basis. Quaternions are normalized with
canonical sign. Local and final binary32 world reconstruction must each satisfy
the per-element relative/absolute 2^-16 tolerance. Nonfinite/unrepresentable
results, singular/ill-conditioned parents and non-TRS shear reject InvalidArgument
unchanged; exactly zero child scale axes remain supported.

Stale/closing/pending-destroy participants cancel; same-Level, distinct and
acyclic participants are required. Every rejection preserves parent/local values;
settlement can refresh derived caches. Legacy SetParent/ClearParent remain
local-preserving and still accept alive pending-destroy participants.
The [native tests](Tests/EntityReparentTests.cpp) cover both policies, numerical
boundaries, deterministic degenerate axes and atomic rejection. Scoped results
are in the original [T048–T050 record](../../../../specs/014-playobject-components/evidence/reparent-foundation.md)
and the subsequent [scene attachment checkpoint](../../../../specs/014-playobject-components/evidence/scene-attachment.md).

## Framework component support (T051–T058)

[ADR-0027](../../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
keeps components above World. The technical checked reparent operation above is
implemented. Framework now queues attachment at the managed OnTick boundary and
copies retained operation outcomes; it uses this same technical operation without
World knowing components. The owner fences captured work. @root borrows an existing Entity, ordinary scene
members own Entities, behavior members need none. EntityId/layout, capture budget
and extraction ownership remain; no Framework dependency or World:Object stage 3.

Supported Framework composition and authority are described in the
[component contract](../../../../Docs/Architecture/Contracts/components.md) and
[authoring guide](../../../../Docs/Guides/component-authoring.md). The technical
ownership and numerical contracts above are unchanged by that integration.

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented within `World` technical drawable extraction (`RenderItem` `144 B`, `RenderContent` `48 B`).**

Stores compact generation-qualified technical `RenderSelectionId` values alongside legacy visual content and keeps one extracted `RenderItem` per drawable `Entity`, introducing zero model semantics, component pointers, per-section Entities, or World:Object stage-3 conversion.

Authority: [ADR-0028](../../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Scoped evidence: [layout accounting](../../../../specs/015-mesh-model-composition/evidence/layout-accounting.md) and [traceability](../../../../specs/015-mesh-model-composition/evidence/traceability.md).
