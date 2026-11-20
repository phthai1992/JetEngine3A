# Level management

Scope: direct main roots and bounded additive populations. Owner: GameFramework/SceneFramework/EngineRuntime/World.
Reviewed: 2026-11-12. Authority: [ADR-0026](../Decisions/0026-level-centric-management.md)
and retained lifecycle/resource clauses of ADR-0025, extended by
[ADR-0027](../Decisions/0027-extensible-playobject-components.md) for the accepted
component/Level-v3 target in the final section. Existing behavior below remains implemented.

Both PlayGame and PlayObject issue the same
[PlayLevelManager](../../../Framework/Source/GameFramework/Public/PlayLevelManager.h).
Reacquire it every callback. It borrows the exact session/epoch/outer issuer and
candidate ceiling; copies own no queue/provider/World and never rebind after travel.
Retain inert request tokens and copied observations instead. Configure, construction,
cleanup and outside-invocation access confer no manager authority. Safe worldless
OnFrame permits open/status/statistics; candidate lookup/visibility is own-only,
candidate commands stage until commit, and global trim is denied there.

OpenLevel takes an included kind-5 AssetId and preflights main plus up to three
required initial populations. Safe preflight failure preserves the published World.
At WorldTransition close old populations in reverse admission order, persistent
last, with every Stop before any Release. Only certified managed/native/CPU-scope
drain permits World release. Then create a fresh World with main in slot zero,
Configure/Prepare required cohorts, BeginPlay once, Start/settle/Ready and publish
the entire initial set atomically. Same-main and additive-as-main reopen both
restart identities. PlayGame and the session ObjectTable survive ordinary travel.
Post-close failure cannot restore old gameplay; safe worldless recovery remains.

LoadStreamLevel and PreloadStreamLevel admit any included AssetId without a static
World declaration. One instance per asset, at most 16 concurrent populations/intents
including persistent. Reserve before IO/constructors, reject capacity without
evicting survivors. Native LevelId mappings are distinct from admission indices.
One fair bounded reconciliation performs at most one activation batch per transition.
Activation affects only its candidate, preserving survivor identity/time/viewpoint.

Preload's minimum Loaded target retains validated config/technical resources with
zero population/hooks. It cannot downgrade Active/pending Active and rejects
pending unload. Activation consumes retained config; discard retains charges until
cancellation acknowledgement. Main-only settings do not apply during streaming.

Unload queues logical close after outer callbacks unwind. It expires target views,
stops admission/update/extraction and runs once-only restricted cleanup. Native
objects/entities, transform settlement and CPU scope drain at DeferredRelease.
Persistent unload rejects. Association reuse waits for members, native groups,
plans, cancellation and newer intent to drain; failed revisions never retry implicitly.
Unadmitted status is Unloaded without slot allocation. One 64-record session history
retains terminal outcomes until eviction and owns no plan. Old tokens never target
a replacement World; history eviction reports NotFound.

At most four required/retained preparation owners share one unique 4 MiB source
pool, including cancellation/destination work. Other bounds remain aggregate:
32 Asset scopes, 64 nodes, 1024 demands, 64 files/visual tuples, two shader recipes.
No cap multiplies per Level. Logical close is separate from L3 packet/fence/resource
retirement; no Level pointer enters those records. Surface reload preserves
gameplay/preparation; session reset drains and invalidates old access.

Legacy/PlayObjects eager profiles and explicit World-root mode retain their meanings.
Do not cast a Level ID into World content fields. Planned spatial streaming, nested
activation, transformed instances, seamless travel, save games and editor remain
outside this contract. See [lifecycle](../04-runtime-lifecycle.md),
[authoring](../../Guides/level-authoring-and-migration.md) and [validation](../../Validation/README.md).

## Component/Level-v3 composition

Components inherit their immutable owner's World/Level and publication/cleanup
scope. Reacquired managers carry the component plus owner issuer and the current
outer ceiling; an Ending component cannot recover owner/game authority. Ordinary
public camera selection rejects candidate/cleanup ceilings. Additive activation
does not change a survivor camera; main startup stages an explicit component
selection only after required component Start and commits it with publication.
Removing/unpublishing the selected camera clears selection to the defined empty
scene, with no arbitrary fallback. Surface reload preserves component identities.

SceneFramework decodes Level semantic v3 through explicit component codecs;
WorldLevelTool alone parses/canonicalizes/cooks source. Ordered declarations carry
copied owner-local key, stable type key/dataVersion, update flag, validated data
and optional scene placement. The implicit @root wraps the existing owner Entity.
Reject duplicate/reserved keys, invalid parent/type/graph/settings and undeclared
dependencies before constructors. A saved viewpoint targets an explicitly declared
camera by owner UUID/key, not an opaque code-only composition member.

Preload Loaded still constructs zero gameplay owners/components. Retained immutable
configs, descriptors, parent/graph scratch and mutable created-ref mappings charge
the existing unique 4 MiB plan pool including alignment/destructor bookkeeping.
Owner plus component custom data shares 512 KiB/Level, with 16 KiB/depth-8 blocks;
canonical documents cap at 1 MiB/depth 16/131072 nodes. OnCompose additions reserve
before their own constructors; pure preflight cannot predict arbitrary user code.
Post-close failure retains safe worldless recovery, without restoring old gameplay.

Owner/Level/session closure applies the combined Stop-before-Release order in
[gameplay lifecycle](gameplay-lifecycle.md); native/CPU/GPU retirement ownership
does not change. Component topology has one pending operation and one retained
terminal result per scene member, never extra Level history or Asset scopes.
The 16-population/64-history and all aggregate budgets remain shared.

The decoding/composition/cooking and explicit authoring/in-place upgrade paths
are implemented. Both project checkers use real pure component codecs and report
gameplayConstructors=0. The [component contract](components.md) and
[authoring guide](../../Guides/component-authoring.md) describe supported use;
[platform](../../../specs/014-playobject-components/evidence/platform-matrix.md) and
[production](../../../specs/014-playobject-components/evidence/production.md)
evidence retain actual project/profile/device scope.

Level-v1/v2 and eager/Legacy profiles keep their bytes, identities and behavior.
V3 keeps JETCOOK2 definitions, JETCOOK1 technical assets and existing project/manifest
versions. Explicit in-place Level upgrade uses separate schema-2
LevelUpgradeV3 plans/receipts/journals; old schema-1 World-to-Level migration remains
unchanged. Details: [Level-v3 design](../../../specs/014-playobject-components/contracts/level-format.md).

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented in SceneFramework ([ModelDocument](../../../Framework/Source/SceneFramework/Public/ModelDocument.h)) and GameFramework ([PlayLevel](../../../Framework/Source/GameFramework/Public/PlayLevel.h), [PreparedModel](../../../Framework/Source/GameFramework/Public/PreparedModel.h)).**

Opt-in Level semantic schema `4` adds `preparedModels`, `runtimeMaterials`, placed model components, and per-node `[objects.components.nodeOverrides]` while retaining immutable `PreparedModelStore` entries (`<= 64` models, `<= 64` layouts) in the unique `4 MiB` `PlanPool` after transient `PreparedLevel` scratch disposal. Preload `Loaded` constructs zero gameplay objects. Source-initial behavior components and post-`Ready` runtime `AddComponent` calls keep their distinct existing cohorts without owner hook replay.

Authority: [ADR-0028](../Decisions/0028-mesh-sections-and-model-composition.md). Scoped evidence: [traceability](../../../specs/015-mesh-model-composition/evidence/traceability.md) and [layout accounting](../../../specs/015-mesh-model-composition/evidence/layout-accounting.md).
