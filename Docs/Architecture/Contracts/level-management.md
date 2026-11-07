# Level management

Scope: direct main roots and bounded additive populations. Owner: GameFramework/SceneFramework/EngineRuntime/World.
Reviewed: 2026-11-07. Authority: [ADR-0026](../Decisions/0026-level-centric-management.md)
and retained lifecycle/resource clauses of ADR-0025.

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
