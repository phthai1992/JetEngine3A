# Architecture Decision Records

Architecture Decision Records capture choices that materially affect module boundaries, dependencies, lifecycle, persistent formats, or long-term maintainability.

## Index

| ADR | Status | Decision |
|---|---|---|
| [0001](0001-separate-engine-framework-and-projects.md) | Accepted | Separate Engine, Framework, and game Projects |
| [0002](0002-isolate-the-forge-behind-a-backend.md) | Accepted; partially superseded by 0004 and 0006 | Isolate The Forge behind ForgeBackend |
| [0003](0003-document-architecture-before-implementation.md) | Accepted | Establish architecture documentation before implementation |
| [0004](0004-use-foundation-application-host.md) | Accepted; partially superseded by 0006, 0016 and 0019 | Use The Forge application host at a private Launcher boundary |
| [0005](0005-foundation-android-host.md) | Accepted; partially superseded by 0006 and 0019 | Reuse the foundation Android host with late-bound presentation surfaces |
| [0006](0006-public-forge-math-gateway.md) | Accepted | Expose pinned Forge math through one Core gateway |
| [0007](0007-engine-owned-world-lifetime.md) | Accepted; partially superseded by 0025 | Move the World container into engine ownership |
| [0008](0008-handle-based-entity-core.md) | Accepted; partially superseded by 0009 and 0011 | Adopt a handle-based entity core in the Engine World, reserving Actor semantics for Framework |
| [0009](0009-render-scene-boundary.md) | Accepted; partially superseded by 0015, 0016 and 0018 | Add the RenderCore and Renderer modules and cross the render boundary with an immutable scene snapshot |
| [0010](0010-depth-buffer-reverse-z.md) | Accepted | Give the render surface a device-owned depth buffer and adopt reverse-Z as the engine's one depth convention |
| [0011](0011-object-runtime-and-owned-object-model.md) | Accepted; partially superseded by 0012 and 0013 | Add an L2 Object Runtime, make World an engine object with one identity, and keep entity storage slot-based |
| [0012](0012-restrict-object-mutation-authority.md) | Accepted; partially superseded by 0024 | Restrict object mutation authority to the sequencer and expire world-close capabilities |
| [0013](0013-scope-object-identities-to-registry-domains.md) | Accepted | Scope runtime object identities to nonreused registry domains |
| [0014](0014-normalize-input-events-for-pc-and-android.md) | Accepted; partially superseded by 0019 | Normalize ordered input events and contact lifetimes on PC and Android |
| [0015](0015-gpu-resource-retirement-and-binding-contracts.md) | Accepted | Separate CPU handles from GPU retirement and declare shader bindings |
| [0016](0016-versioned-cooked-assets-and-async-residency.md) | Accepted; partially superseded by 0025 | Version cooked assets and separate identity from CPU/GPU residency |
| [0017](0017-declare-module-and-validation-catalogs.md) | Accepted | Share module ownership and validation inventories between platform tools |
| [0018](0018-reject-invalid-runtime-time-and-view-values.md) | Accepted | Reject invalid time and view construction explicitly |

| [0019](0019-use-private-native-input-adapters.md) | Accepted; partially superseded by 0020 | Acquire native input privately while retaining an unchanged upstream host |

| [0020](0020-acquire-native-physical-keyboard-input.md) | Accepted | Exclusively acquire physical keyboard raw input without replacing another collection owner |
| [0024](0024-playobject-and-playworld-gameplay-layer.md) | Accepted; partially superseded by 0025 | Add the thin Framework PlayObject/PlayWorld gameplay layer and checked Engine integration |
| [0025](0025-authored-worlds-and-additive-levels.md) | Accepted; partially superseded by 0026 | Author World compositions and independently owned additive Levels with config-based startup |
| [0026](0026-level-centric-management.md) | Accepted | Open Level assets into engine-managed Worlds through one checked Level manager; partially replaces 0025 authoring/admission rules |

ADR0019 was explicitly accepted by the repository owner in this implementation
chat. It replaces only 0014's IInput-only/revision gate and the Android entry
restriction of 0004/0005; their event, loop, surface and public-type contracts
remain binding. No foundation fork is a production dependency.

ADR-0012 through ADR-0018 were accepted on 2026-10-31 by the repository
owner/task requester for every affected scope, with the explicit evidence
`Tôi chấp nhận ADR 0012–0018 và đề xuất sửa Constitution II.` The accepted
[cooked-byte amendment](../../../.specify/memory/proposals/0001-cooked-content-byte-source.md)
is authoritative in Constitution 4.0.0 before ADR0016 takes effect. Approval is
recorded; source implementation, foundation capability proof and PC/Android
acceptance are separate unfinished gates in the [remediation plan](../../../specs/010-architecture-remediation/plan.md).

Lineage: 0012 replaces0011 client/apply/close/release-admission rules;0013 replaces
its ObjectId layout/domain claim;0015 replaces0009 fixed bindings/retirement and
scene/upload-capacity coupling;0016 replaces0009 built-in content and extends
0004's private host role only by the accepted read-only byte adapter;0018 replaces
0009 identity-on-invalid-view fallback. Their predecessors' historical decision
bodies remain unchanged. World:Object stage3 remains deferred.

ADR-0011 was accepted on 2026-08-20. It changes two things in ADR-0008 and
nothing else. It narrows the ban on a common object base class to **entity
storage**, so the `World` container itself becomes an `Object` with class-level
type identity at the L2 Object Runtime tier that
[09-runtime-layers.md](../09-runtime-layers.md) reserved and left empty. And it
supersedes ADR-0008's `EntityId` correction note: the three-field handle widens
to carry the World's full `ObjectId` so that `WorldId` can be deleted and a
World has exactly one identity, the reason for the world tag being unchanged.

It **reaffirms** ADR-0008's rejection of a garbage collector, at L2 as well as
L5, and **confirms unchanged** ADR-0007's rule that a World is created and
destroyed only by `WorldContext`, only in `WorldTransition`. An earlier draft
proposed a tracing collector and was withdrawn before review. ADR-0008's
handle-based entity core, vocabulary rule, deferred-release destruction model,
and two-consumer condition are unaffected either way.

ADR-0009 supersedes exactly one clause of ADR-0008 — the sentence naming a
camera record as the second built-in. ADR-0008's entity core, vocabulary rule,
deferred-release destruction model, and two-consumer condition on a generic
component system all remain authoritative.

ADR-0006 supersedes only the absolute public-Forge-type clauses in ADR-0002,
ADR-0004, and ADR-0005. Their graphics translation, application-host, Android,
lifecycle, ownership, and non-math containment decisions remain authoritative.

The public math exception remains the exact
`Engine/Source/Runtime/Core/Public/Math.h` gateway including only
`Common_3/Utilities/Math/MathTypes.h` and exposing `Vec2`, `Vec3`, `Vec4`,
`Quaternion`, `Mat3`, `Mat4`, `MatrixTransform`, and `Transform` under
`JetEngine::Math`. Graphics, renderer, resource, command, swapchain, window,
Android-native, application-host, and all other non-math Forge types remain
forbidden from general public contracts. Constitution4.0.0 additionally authorizes
only the private read-only cooked-byte adapter through public IFileSystem; no
non-math native/public type exception is added.

## Feature012 acceptance record (2026-11-03)

The repository owner / task requester approved ADR-0025 for every affected owner:
`Duyệt ADR-0025 cho toàn bộ phạm vi ảnh hưởng. Hãy tiếp tục thực hiện T002–T006 để hoàn tất Phase 1.`
The actual ADR records scope, date and evidence. Approval must not be requested
again. It supersedes only ADR0007's synchronous opening for the new deferred
composition, ADR0024's named Level/publication/cleanup/resource extensions and
ADR0016's named format/catalog/World-only demand restrictions. Predecessor
decision bodies remain historical; identity, apply, fence, packet and Foundation
guarantees survive. Acceptance and architecture synchronization are distinct from
feature source, two-project proof and native/device acceptance.

## Feature013 acceptance record (2026-11-05)

[ADR-0026](0026-level-centric-management.md) was explicitly accepted by the
repository owner / task requester for all affected scopes: `duyệt`, responding
to the question asking acceptance of the actual ADR for all affected scopes and
continuation of T002-T020. Its acceptance record contains the question/evidence.
Do not request approval again. The [Level-centric plan](../../../specs/013-level-centric-management/plan.md)
distinguishes the accepted target from source and platform evidence still pending.

Lineage: 0026 partially supersedes 0025 D2 authored-World roots, D3 declared-slot/
split-management commands and D6's sixteen-declared-slot interpretation. It retains
one native World, downward dependencies, identity layouts, apply/publication/cleanup
safety, shared preparation/request/resource bounds, packet/fence and Foundation
guarantees. ADR-0025's accepted decision body is not rewritten. Baselines and both
new concrete project proofs remain required before dependent shared extraction.

## Numbering

Use the next unused four-digit number. ADR numbers are never reused, even if a decision is superseded.

## Lifecycle

1. Copy `../Templates/adr-template.md`.
2. Set status to `Proposed`.
3. Review affected owners and alternatives.
4. Change status to `Accepted` when the decision is approved.
5. If the choice changes, create a new ADR and mark the old ADR `Superseded`.

Accepted ADR text is historical. Correct spelling or links in place, but record a new ADR for a semantic change.

## Feature010 P2 proposals

- [0021 Scheduling/access/variable-step](0021-schedule-private-work-with-owner-thread-apply.md): Proposed, T091 acceptance pending.
- [0022 Frame packet leases](0022-publish-bounded-frame-packets-with-leases.md): Proposed, T093 acceptance pending.
- [0023 Bounded diagnostics](0023-bound-diagnostic-retention-and-export.md): Proposed, T095 acceptance pending.

These proposals confer no implementation authority.

## P2 acceptance record (2026-11-01)

The repository owner explicitly approved ADR0021, ADR0022 and ADR0023 together:
"Duyệt cả ADR0021–0023". Their status is now Accepted; earlier Proposed listings
remain historical. Source implementation and matching acceptance evidence are
still required under T092/T094/T096. Do not request these approvals again.

## Feature011 acceptance record (2026-11-02)

The repository owner / task requester explicitly approved [ADR-0024](0024-playobject-and-playworld-gameplay-layer.md) with `ok, duyệt ADR-0024` after the I1/U1/C1 fixes and the clean cross-artifact review. Acceptance covers every affected owner scope and the complete reviewed decision; do not request the same approval again.

ADR-0024 partially supersedes ADR0012 only for its explicit initialized admission/request and checked cleanup extensions, and supersedes the project-only session-adapter placement wording in runtime lifecycle documentation. The one native World, downward compile dependencies, native apply authority, no-RC/no-GC/no-reflection policy and existing resource guarantees remain binding. Source implementation, authoritative module/lifecycle synchronization and native/device evidence remain separate tasks in [feature011](../../../specs/011-playobject-lifecycle/tasks.md).
