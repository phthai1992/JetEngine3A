# Contract: Level-root authoring, cooking and explicit migration

- Status: Implemented and verified under accepted ADR-0026 through Phase 9 (2026-11-06). Both explicit source migrations, fresh guarded isolated workflows, deterministic closure, actual checkers and full native/APK matrix are reconciled in [final traceability](../evidence/traceability.md).
- Owners: Project content, SceneFramework semantics, Framework WorldLevelTool,
  shared build/staging and Asset generic catalog/envelope validation.
- Related: [spec](../spec.md), [runtime](runtime-lifecycle.md),
  [Feature 012 wire recipe](../../012-world-level-streaming/contracts/cooked-content.md).

## Level schema 2

Retain `.jetlevel` TOML 1.0 and sibling `.meta` with kind=level/unchanged stable
AssetId. Keep the exact v1 population/object/technical-dependency meanings and
limits. Schema 2 adds only optional `initialStreamingLevels` and `viewpoint`:

```toml
format = "jetlevel"
version = 2
name = "Main"
dependencies = []
objects = []
initialStreamingLevels = ["Content/Levels/RoomA.jetlevel"]
```

That is a valid empty main population with one initial additive population; an
ordinary empty main omits the last field. For a populated document use the existing
`[[objects]]` records instead of also specifying `objects=[]`.

Optional `[viewpoint]` has exactly `object`, `verticalFovRadians`, `nearPlane`,
`farPlane`; object is a local UUID belonging to this document's population.
No Level qualifier or runtime identity is serialized. Validate finite projection
and invertible selected placement with the existing math rules. Absence means no
automatic viewpoint or engine-created camera. Cross-Level startup viewpoints are
not introduced; migration rejects that case with manual-remediation guidance.

`initialStreamingLevels` is an ordered array of 0..3 project-relative Level paths,
resolved through sidecars to distinct AssetIds in cooked DVAL. No self-reference,
duplicate, wrong kind, invalid/traversing/case-colliding path or package dependency
cycle. Main plus these entries are required startup populations and publish together.
Opening metadata on an initial/additive asset is not recursively activated.

There is no serialized persistent flag and no mandatory slot key: persistent is
the role assigned by OpenLevel; public targets are Level AssetIds. New starters
create `Main.jetlevel` directly, with optional independently authored stream samples,
not a mandatory `.jetworld` or extra Common population.

Schema-1 Level source/payload remains readable with empty opening metadata. Exact
unknown-field rejection remains: new properties under version=1 are not accepted.
DataVersion/codecs/local UUID/type/name/transform/visual fields retain their contracts.
Custom `dependencies` stays restricted to technical kinds 1..3; initial references
are a separate semantic list, not a loophole for nested gameplay/config references.

## Startup and package selection

New project metadata uses schema 3, retaining the existing checked factory fields
and `LevelStreamingCookSources`. New LevelStreaming mode uses:

```ini
[Levels]
GameDefaultLevel=Content/Levels/Main.jetlevel
EditorStartupLevel=Content/Levels/Main.jetlevel
```

`GameDefaultLevel` is required, EditorStartupLevel optional. Preserve the existing
strict UTF-8/portable path/unknown/duplicate/narrow-INI rules. Editor selection is
validated independently and is not an automatic shipping root.

Project.psd1 schema 3 may include `AdditionalLevelRoots`, a project-relative Level
path array. Roots are the selected game Level plus that array, deduplicated by
AssetId. Every target intended for runtime selection must be included through
these roots or their dependency closure; no per-main-World slot list is required.

Schema-2 World-root projects remain an explicit legacy mode with `[Worlds]`,
GameDefaultWorld and AdditionalWorldRoots. Reject mixed old/new sections, keys or
root inventories, and mode/schema disagreement. Legacy/PlayObjects schema-1/2
shipping behavior and technical CookSource semantics remain unchanged.
Schema 3 also keeps Legacy/PlayObjects factory fields and CookSource usable in
those profile selections; their eager build/runtime paths do not acquire a
dependency on the new Level-root boot/parser/provider workflow.

## Cooked format and closure

New definition/merged Level-root manifests use SchemaVersion=2, `StartupLevel`
and `LevelRoots`; do not put Level IDs into StartupWorld/WorldRoots. Technical
AssetCooker input manifests remain schema 1. Legacy World-root output stays
schema 1 with its original field meanings; readers dispatch explicitly.

Keep JETCOOK2 envelope version 2, DVAL encoding version 1 and LevelDocument kind 5.
Semantic Level version is 1 or 2 independently of the envelope. No new content kind
or per-Level WorldDocument wrapper is needed. A new package may contain zero kind-4
assets; content checkers, wire oracles, staging and APK inspection must allow this.

For semantic version 2, exact direct DEPS is the sorted union of:

1. Existing declared technical dependencies and inferred mesh/material references.
2. Direct initialStreamingLevels AssetIds.

Traverse technical material/texture and Level opening edges separately for complete
package closure; do not flatten transitive DEPS into parents. Resolve/validate the
bounded dependency graph before publishing any output; reject cycles explicitly.
Each Level's native config/codec dependencies remain a subset of its technical
population dependencies, not its initial-stream references.

Update Asset's generic definition dependency-kind validation to allow kind 5 ->
kinds 1..3 or 5, while continuing to reject missing/mismatched ID/key/wrong kind.
SceneFramework separately enforces v1 technical-only and v2 exact semantic DEPS.
Asset must not parse gameplay startup/viewpoint/codec semantics.

Package closure is not the resident demand set. When streamed/preloaded, hold its
own definition and technical population demands only; do not preload or charge
uninstantiated startup populations just because they appear in package DEPS.
OpenLevel explicitly prepares main plus required initial populations.

Retain the Feature 012 length-prefixed ContentKey recipe and `JetWorldLevelCook/1`
domain string; use the actual Level semantic version in the semantic-schema u32
component (v1=1, v2=2), with the unchanged canonical-body/target/ordered-DEPS inputs.
Changing an initial reference or dependent key invalidates the appropriate parent
key. Unchanged v1 and JETCOOK1 technical source retain their bytes/keys. Unsupported
new semantics require an explicit recook, not native-memory compatibility.

Cook transactionally under ignored roots; two unchanged runs preserve bytes,
membership and unchanged-file timestamps. Validate complete closure, <=64 per-project
catalog records and <=2 deduplicated shader recipes before replacing a successful
package. Combining staging for two projects does not expand either runtime catalog.

## Boot and public status migration

Extend graphics-free EngineRuntime boot values with an explicit root-kind tag and
Level field; keep existing World field/defaults for old callers. Implemented names:
`SourceBootOptions.rootKind` (WorldDocument default for existing deferred callers)
and `.level`; `.world` is invalid in Level-root mode. Eager policy remains unchanged.
Generate named field assignments rather than silently changing positional meanings.

Extend copied startup/instance observations with `PlayStartupStatus.level` and
`PlayLevelInstanceInfo.mainLevelAsset`. Existing `.world`/`.worldAsset` continue to
mean authored World AssetIds in legacy mode and are invalid in Level-root mode;
never fabricate a World AssetId equal to the Level's ID. Technical runtime World
identity remains separate, owned by the native World. Operation status adds kind
and target Level AssetId explicitly.

## Explicit source migration

Add host-tool migration planning/apply commands, not implicit runtime conversion:

- `migrate-world --project-root --source <world> --destination <entry-level>
  --dry-run --out <plan.json>` validates representability and emits a change plan without source writes.
- The same invocation with `--apply` creates the entry Level/sidecar after complete
  validation; refuses existing destinations and never deletes the source World.
- `migrate-project --project-root --mapping <json> --dry-run|--apply`
  accepts a schema-1 mapping document with `Worlds` entries containing `Source`
  and `Destination` project-relative paths. Every old game/additional World root
  must be mapped once; sources/destinations are unique and the selected game root
  determines GameDefaultLevel. Editor selection must also be mapped explicitly
  when present, without automatically adding it to shipping roots. Validate all
  mappings first, then update
  INI/schema/root metadata in a journaled operation. No ambiguous inference or
  successful partial migration receipt; interrupted publication requires explicit
  resume/rollback and is not represented as a passing atomic operation.

Each old World becomes a distinct entry Level containing a copy of its persistent
population plus representable viewpoint/active startup list. New entry assets have
new AssetIds; copied local UUIDs remain scoped to each new Level. Existing leaf
Level AssetIds, technical assets, object data/config and source Worlds remain
unchanged. Record old-World -> new-Level identity mapping for callers/tests.

This is essential: Default and Alternate currently share Common but choose different
initial rooms. Replacing both World paths with Common would destroy that difference.
Create DefaultEntry/AlternateEntry assets explicitly instead. Former unloaded
declarations enter AdditionalLevelRoots so manual-load content remains packaged.
Do not convert a World sidecar kind/AssetId in place or overwrite a shared Common.

### Validation and publication protocol

Dry-run is structural and returns a proposed plan as output; it changes no authored
source. It is not a real-codec success certificate. A saved plan contains its
schema/project/root mode, exact source-to-destination mapping/new AssetIds, hashes
of every input and existing file to be replaced, and exact prospective output hashes.

Use the host orchestration script `Scripts/Build/PrepareLevelMigration.ps1`,
to materialize that plan into an isolated ignored project staging tree, cook the
candidate closure and run the selected project's existing real-registry content
checker with zero gameplay construction. Return a receipt bound to plan hash,
project input hashes, staged manifest/payload hashes and actual checker/codec build
identity. WorldLevelTool does not link or import either project's code and cannot
grant this validation by itself. Native/API/APK acceptance remains a later step.

`migrate-world` and `migrate-project` apply require `--plan <json>` and
`--validation <receipt>` matching that plan/project and checked staged bytes, in
addition to the selection arguments above. Missing/stale/failed validation rejects
before source writes. Recheck every input/preimage and destination guard before
publication; changed input invalidates the plan and requires a fresh dry-run/check.
The structural dry-run, isolated checker/ZIP-assessor fixtures and actual post-apply
shipping APK inspection are distinct observations, never substituted for each other.

Apply owns a scoped journal under an ignored migration output root, with states
Prepared -> Validated -> Applying -> Committed or RecoveryRequired. Record each
intended write, preimage backup hash and expected published hash before replacing
that exact file; publish files individually through validated temporary siblings.
Do not claim all files change atomically on every filesystem. Interrupted Applying
is not success and prohibits a second overlapping transaction.

Expose mutually exclusive `--resume <journal>` / `--rollback <journal>` recovery
modes rather than an ambiguous apply flag. Resume verifies each completed write
and remaining preimage; rollback restores/removes only this transaction's files
whose current bytes still match its expected published hash. Concurrent/user edits
cause a named conflict, never a forced overwrite/delete or blanket source restore.
Committed transactions are not silently rolled back. Cleanup removes only proven
transaction-owned temporary paths, never a broad project directory.

Validate all prospective outputs and real project codec checks before publication.
Rejected/ambiguous prepublication migrations change no authored source file. Preserve no-overwrite, move/
duplicate/canonicalize identity rules; move updates v2 initial paths, new INI and
AdditionalLevelRoots as well as supported legacy references. No general editor,
automatic repair, implicit save state or runtime source import is added.
