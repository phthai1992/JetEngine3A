# 0026: Open Levels into engine-managed Worlds through one checked manager

- Status: Accepted
- Accepted: 2026-11-05 by the repository owner / task requester for all affected scopes
- Date: 2026-11-05
- Decision owners: repository owner; EngineRuntime/World; GameFramework/SceneFramework;
  Asset/render lifetime; Framework host tools; Launcher; Sandbox/ContentValidation;
  Windows/Android build and validation owners
- Scope: Level-root authoring/startup, public management access, dynamic streamed
  admission, explicit migration and cooked/package/boot contracts
- Partially supersedes: [ADR-0025](0025-authored-worlds-and-additive-levels.md)
  D2 authored-World roots, D3 declared-slot/split commands and D6's interpretation
  of sixteen declared slots; not its underlying lifecycle/resource guarantees
- Superseded by: none
- Related: [Feature 013](../../../specs/013-level-centric-management/plan.md),
  [Constitution](../../../.specify/memory/constitution.md),
  [runtime layers](../09-runtime-layers.md)

## Context

Feature 012 implements saved Worlds and independent additive Levels with strong
checked ownership and bounded resources. However, a user must author a World
composition plus persistent population, and remember commands split between
PlayGame and PlayWorld. The requester wants to author/select Levels instead and
find all management in one place, like the discoverability of Unreal/Unity.

Runtime World ownership already belongs to EngineRuntime; the requested change
is authoring and facade policy, not moving ownership from the game into Core.
The current implementation also binds streamed targets to static authored slots,
requires kind-4 package roots, and treats opening an already active World as a no-op.
Those are not sufficient for direct-Level opening and AssetId-based streaming.

The initial spec/plan request authorized design only. After T001 review and
presentation of this actual decision, the requester explicitly accepted it as
recorded below. Approval authorizes the target, not completion of implementation
or native/package/device verification.

## Acceptance record

- Approver: repository owner / current task requester, acting for all affected scopes.
- Date: 2026-11-05.
- Evidence: the requester replied `duyệt` to the explicit question
  `Bạn có duyệt ADR-0026 cho toàn bộ phạm vi ảnh hưởng để tôi tiếp tục T002–T020 không?`
- Review: Feature013 T001 reviewed the complete specification, plan, contracts,
  task graph, compatibility, access lifetime and acceptance coverage before approval.
- Scope: the complete D1-D5 decision, alternatives, verification and migration/
  removal strategy. No Constitution amendment or Foundation capability expansion.

| Affected owner scope | Approval |
|---|---|
| EngineRuntime / World | Repository owner, 2026-11-05; same explicit all-scope evidence above |
| GameFramework / SceneFramework / Framework host tools | Repository owner, 2026-11-05; same evidence |
| Asset / render lifetime | Repository owner, 2026-11-05; same evidence |
| Launcher / Sandbox / ContentValidation | Repository owner, 2026-11-05; same evidence |
| Windows / Android build and validation | Repository owner, 2026-11-05; same evidence |

Do not request this approval again. Execution remains limited to the requested
task Phases 1-2 (T001-T020), with authority synchronization, unchanged baselines
and two independent observed consumer proofs still mandatory. ADR-0025's accepted
decision body remains historical; its unchanged lifetime/resource guarantees bind.

## Decision drivers

- One discoverable Level-management surface from either gameplay context.
- A Level is sufficient to author/open a screen; no required World wrapper/Common.
- Explicit replacement versus additive intent and unambiguous asset/instance identity.
- Preserve one native World, checked access, transactional publication and safe drain.
- Reuse existing owners/pools and prove both project consumers before new shared extraction.

## Considered options

1. Keep `.jetworld`, rename APIs and leave management on PlayGame/PlayWorld.
2. Add a process-global/static SceneManager with ambient current World.
3. Add one checked session facade, direct-Level roots and bounded dynamic admission.
4. Combine all operations in `LoadLevel(asset, mode)` with an implicit default.
5. Generate a cooked World wrapper for every Level or copy Unreal's object machinery.

## Decision

**Choose option 3**, with explicit operation names instead of a default mode.

### D1 - Unified public facade, unchanged internal owners

GameFramework/L6 adds PlayLevelManager and identical GetLevelManager getters on
PlayGame/PlayObject. OpenLevel, LoadStreamLevel, PreloadStreamLevel,
UnloadStreamLevel, Level lookup/status and request observation live there.
The value borrows the application arena and does not own a World, provider or
second queue. Keep normal PlayWorld/PlayLevel object access where it belongs.

Manager authority is invocation-bound, session/domain/epoch-qualified, with issuing
World/Level/object identity and inherited candidate/permission ceiling. Reacquire
each callback. A getter through retained PlayGame cannot elevate a candidate.
Safe worldless OnFrame can open/observe; cleanup cannot issue commands. No global
resolver, singleton, TLS, RC, new object identity or new ordinary-header dependency.

### D2 - Levels are the authored entry assets

OpenLevel accepts an included LevelDocument AssetId, prepares a bounded in-memory
opening descriptor and creates a fresh engine-owned World with that Level in
persistent slot zero. Opening the current main or an additive asset still replaces
the complete World; identical pending requests may coalesce. This is ordinary
replacement, not seamless travel or actor transfer.

Add optional main-only initial streams/local viewpoint in Level semantic schema 2,
strict Level-root INI/project/manifest/boot versions and explicit field meanings.
Schema-1 leaf populations stay readable. No required authored/cooked World wrapper,
implicit camera, recursive activation or World AssetId fabricated from a Level ID.

### D3 - Dynamic bounded streamed admission

Load/preload by included AssetId without authored World declarations. L4 owns
asset-to-slot/attempt mapping for sixteen admitted populations/intents including
persistent, generation-safe reuse and deterministic admission-order close.
One instance per asset per World; no repeated/transformed instances. Preserve
fairness and one activation batch per transition. L5 remains technical membership;
L3 packets contain no Level/World handles or gameplay semantics.

The single 64-record history belongs to the session and survives World table reset
until terminal eviction. History does not own preparation; four retained owners
and the source's existing 4 MiB pool count cancellation/destination work together.
No cap increases or per-Level multiplication.

### D4 - Preserve startup, close, permission and resource safety

Reuse destination preflight while old published content survives; safe validation
failure preserves it. After irreversible close, no restoration is claimed.
All old Stop passes precede Release, persistent last; certify native/member/scope
drain before World release. Unsafe cleanup retains owners and blocks progress.
Atomic initial/additive publication, once-only hooks and candidate command staging
remain. Old-generation commands never resolve against a replacement World.

GPU pins/fences may retire beyond logical close without retaining World pointers.
Surface recreation preserves gameplay; actual session reset drains and invalidates
old access. No host loop, threading model, backend or Forge role changes.

### D5 - Versioned closure and non-destructive migration

Keep JETCOOK2 envelope/DVAL encoding/kind 5, version the Level semantic body and
hash component. Main startup references are direct Level DEPS for packaging, not
automatic additive resident demands. Asset may validate generic Level-to-Level
kind edges; SceneFramework retains semantic/codec authority.

Migrate old Worlds explicitly to distinct entry-Level assets, retaining source
Worlds and existing leaf identities. Default/Alternate sharing Common must not
collapse into one root. Reject ambiguity/cross-Level viewpoint loss before writes.
Keep Legacy/PlayObjects and explicit old-mode compatibility; never reinterpret
old World IDs, INI fields or receipts as new Level semantics.

## Rationale

The public interface can be simple without exposing internal ownership boundaries.
One narrow facade improves discovery while the existing lower-owned services
remain independently testable. Direct Level roots remove redundant authoring;
dynamic slots reuse already established native group/lifetime machinery.

## Consequences

### Positive

- One getter/type for gameplay authors and no required World document.
- Explicit main replacement versus additive behavior; fresh-world reopening.
- No new module/dependency direction, Core responsibility, Foundation capability or GC.
- Reuse existing parser, codecs, scopes, queues and real resource release contracts.

### Negative

- Coordinated format/boot/tool/fixture/project migration and mandatory recook for v2.
- Invocation-bound manager values must be reacquired; stored tokens remain usable.
- Request history must be separated from resettable membership without doubling bounds.
- Limited migration rejects cases outside the local-viewpoint/main-settings contract.

### Follow-up work

- Affected-owner review/acceptance is recorded above; dependent source still
  requires authority synchronization and the baseline gates.
- After acceptance, synchronize architecture/module contracts and predecessor index
  lineage without rewriting accepted decision bodies.
- Capture same-source baselines, implement necessary default-compatible technical
  seats and prove the new behavior in both project-owned consumers before extraction.
- Generate dependency-ordered tasks separately; implement tests before behavior and
  register only present sources on both native graphs.
- Migrate actual projects/callers, then execute complete native/package/production evidence.

## Validation

[Feature 013 verification](../../../specs/013-level-centric-management/contracts/validation.md)
defines 18 oracles for 24 requirements, six outcomes and 23 scenarios. Include
ordinary-header/permission negatives, same-asset restart, undeclared packaged
streaming, >16 historical assets, shared 64-record history, >=100 mixed cycles,
>64 visual tuples, complete exact packages and real held-packet/fence observations.
Windows and explicitly selected MuMu are required; physical hardware is not.
No native/device acceptance is implied by writing the plan or accepting this ADR.

## Migration or removal strategy

Preserve default-compatible old seats while callers migrate, then remove competing
Level-centric entry points only after both projects/graphs pass. Old World-root
mode is explicitly identified, not a silent fallback. Removal stops requests,
cancels/drains plans, checked-closes all populations, expires arena bindings and
drains lower-service obligations before deleting factories/source. Source Worlds
remain user work until their owner explicitly authorizes removal.

## Revisit conditions

Need for cacheable manager authority, multiple/transformed instances, nested startup,
cross-Level viewpoints, per-World GameMode/GameState, editor/partitioning, actor
transfer, save games, seamless/network travel or measured caps preventing real content.

## References

- [Research and primary engine references](../../../specs/013-level-centric-management/research.md).
- [Manager contract](../../../specs/013-level-centric-management/contracts/level-manager.md).
- [Authoring/migration contract](../../../specs/013-level-centric-management/contracts/authoring-and-migration.md).
- [ADR-0024](0024-playobject-and-playworld-gameplay-layer.md),
  [ADR-0025](0025-authored-worlds-and-additive-levels.md).
