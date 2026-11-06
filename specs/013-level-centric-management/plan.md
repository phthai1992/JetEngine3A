# Implementation Plan: Level-centric Management

**Branch**: `codex/010-architecture-remediation-p1` (actual existing checkout)

**Feature key**: `013-level-centric-management` | **Date**: 2026-11-05

**Spec**: [spec.md](spec.md)

**Input**: Agreed engine-managed Worlds, Level-only entry assets and one checked
PlayLevelManager surface; the requester asked for specification and implementation planning.

**Status**: All nine task phases (T001-T110) are implemented and verified,
2026-11-06. Final acceptance includes all 30 native selections, both fixture
inventories, four real production and four lifecycle observations, measurements
and the executed quickstart on one frozen native source/profile.
See [closure](closure.md) and [traceability](evidence/traceability.md).
Earlier [migration](evidence/migration.md), [resource/package](evidence/us6-resources-packaging.md)
and [preload/presentation](evidence/us5-preload-presentation.md) checkpoints remain historical.
[ADR-0026](../../Docs/Architecture/Decisions/0026-level-centric-management.md)
is Accepted (2026-11-05), with the requester's explicit `duyệt` recorded in the ADR.
Feature012/commit `ad78f6e` remains the immutable pre-feature comparison snapshot;
the new native/provider/history foundations are recorded below.

## Summary

Users author/select a Level, not a required World asset. OpenLevel prepares that
Level's main-screen settings, safely closes the entire old World and creates one
fresh World with the target in persistent slot zero. LoadStreamLevel adds an
included Level to the current World without changing its identity/time/populations.
Preload/unload/lookup/status live beside these operations on one PlayLevelManager,
obtained through identical GetLevelManager getters on PlayGame/PlayObject.

The manager is a thin checked invocation-bound borrow, not a singleton or new
owner. Existing L4 sequencing, L5 native groups, L6 managed lifecycle/codecs and
L3 byte/residency/packet/fence obligations remain. Replace static authored-slot
admission with bounded dynamic AssetId admission and retain one session request
history across World replacement. Remove redundant World authoring, not lifetime safety.

## Technical Context

**Language/Version**: Existing C++17, MSVC Windows and Android NDK/Clang; host
PowerShell tooling and pinned private toml++ v3.4.0/TOML 1.0. No new dependency.

**Primary Dependencies**: GameFramework facade/arena/private adapter and public
Host provider seam; SceneFramework codecs/plans; EngineRuntime WorldContext and
request sequencing; World groups; Asset catalog/bytes; existing Renderer/RenderCore
obligations. Engine knows no Framework schema and host tools remain outside Runtime.

**Storage**: Versioned `.jetlevel` source + `.meta`, narrow `[Levels]` INI and project
schema 3; explicit Level-root manifest schema 2/boot tag. JETCOOK2 kind 5/envelope 2,
DVAL encoding 1 and Level semantic v2. Read v1 populations and explicit old World-root
mode without changing their meanings. No generated kind-4 wrapper per Level.

**Testing**: [18 oracles](contracts/validation.md), module/contract suites first,
two actual project-owned Level-root proofs, ordinary-header/ownership negatives,
independent wire/closure checks, full native/profile/APK matrix and real production
packet/fence/surface/reset/shutdown evidence. No test pass is inferred from planning.

**Target Platform**: Windows x64 Debug/Release/Automation; Android arm64 Debug/Release
executed on the explicitly selected MuMu, not physical hardware. Windows generation
remains independent of Android tooling. Preserve emulator/native-bridge provenance.

**Project Type**: Existing native engine + Framework host tooling + two independent
projects, using the existing LevelStreaming profile with explicit content-root mode.
Legacy/PlayObjects eager profiles remain unchanged; no new product-area/module.

**Performance Goals**: Preserve bounded nonblocking data advancement and one
activation batch per WorldTransition; no runtime source parsing or busy wait.
Measure actual preflight/close/activation/unload times and current/high-water
resource charges; promise neither hitch-free constructors nor seamless travel.

**Constraints**: 16 admitted populations/intents including persistent; <=4 required
initial populations and retained preparation owners; one shared 64-record request
history; existing 4 MiB source plan/config/boot reservation from 160/60 MiB CPU
allowances, leaving 156/56 MiB minus metadata for Asset. Preserve 2048 objects/pending,
4096 commands, 128 types, 4 MiB Framework metadata, 8 MiB native object requests,
64 KiB/object, 32 Asset scopes/64 nodes/1024 demands, 64 files/tuples and two shaders,
plus existing GPU/retiring/IO/upload/packet caps. No per-manager arena allocation.

**Scale/Scope**: Six stories, 24 requirements, six outcomes, 23 scenarios; both
projects, >=100 mixed cycles each, >16 historical Level assets and >64 historical
visual tuples under unchanged bounds. No editor, partitioning, networking, actor
transfer, GameMode/GameState, nested/repeated instances, GC/reflection or save games.

## Constitution Check

**Before research**: pass for a documentation proposal; source gate explicitly closed.

| Principle / gate | Proposed disposition |
|---|---|
| I - Downward dependencies | Manager/semantics remain L6, sequencing L4, groups L5, resources L3. No new upward or Private-header edge. |
| II - Forge/math containment | No new Foundation role or exposed Forge/OS/Android-native type; engine-owned API values remain allowed and the exact Core math gateway stays unchanged. |
| III - Foundational Core | No manager, startup schema, parser or global resolver in Core. |
| IV - Accepted ADR before implementation | ADR-0026 is Proposed; no dependent source/vendoring/build migration until actual affected-owner acceptance and authority synchronization. |
| V - Ownership/lifetime | Exact invocation epoch, session/origin generations, candidate ceiling, safe-point close, cancellation acknowledgement and no-RC obligations are explicit in contracts. |
| VI - Proportional verification | All scenarios/requirements map to named oracles and concrete native/package/production seats; not paper passes. |
| VII - Generated output | Only authored design/feature state created; future cook/build/receipts stay ignored and reproducible. |
| Two implemented consumers | Prove new Level-root/direct-asset needs independently in Sandbox/ContentValidation before new generic facade/provider/tool extraction. Existing group machinery is reused, not needlessly re-proven. |
| Sequencing | Each later task leaves Windows buildable; public/native contracts compile on Android before checkpoint. Separate World storage/extraction/backend concerns. |

**After design**: same pass for proposal, no exception or Constitution amendment.
Source readiness remains blocked on ADR acceptance, baselines and the applicable
two-consumer gates, not on unanswered requirements. Accepted ADR-0025 is not edited
or relabelled by this workflow. Authoritative module/lifecycle docs update only
after acceptance, before dependent implementation.

## Project Structure

### Documentation (this feature)

```text
specs/013-level-centric-management/
├── spec.md
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── tasks.md
├── checklists/requirements.md
└── contracts/
    ├── level-manager.md
    ├── runtime-lifecycle.md
    ├── authoring-and-migration.md
    └── validation.md
Docs/Architecture/Decisions/0026-level-centric-management.md
```

Tasks were generated subsequently by speckit-tasks, not by the plan workflow.
[tasks.md](tasks.md) now records the dependency-ordered execution graph; every task
was unchecked at generation. Current progress is recorded in that file; no source
implementation completion is implied.

### Source Code (existing seats and proposed additions, not created here)

```text
Framework/Source/GameFramework/
  Public/PlayLevelManager.h                    # new proposed facade
  Public/{PlayGame,PlayObject,PlayTypes}.h       # getter/status values
  Private/{PlayLevelManager,PlayApplication}.*  # routing/exact epoch checking
  Private/{PlaySessionAdapter,PlayWorldState,PlayDispatcher}.*
  Public/Host/PlayLevelContent.h                # direct-root provider values
  Tests/                                      # manager/access/lifecycle contracts
Framework/Source/SceneFramework/
  Public/LevelDocument.h; Private/CookedLevelDocument.cpp
  Private/{LevelContentSession,PreparedLevel}.*; Public/Host/ContentCheck.h
Framework/Source/Programs/WorldLevelTool/
  Private/{SourceDocumentParser,StartupConfigParser,WorldLevelCooker,AuthoringOperations,Main}.cpp
  Tests/{SourceSchemaTests,AuthoringOperationsTests}.cpp
Engine/Source/Runtime/EngineRuntime/
  Public/{LevelTransitionTypes,IGameInstance}.h
  Private/{EngineRuntime,WorldContext,LevelTransitionQueue}.*; Tests/
Engine/Source/Runtime/Asset/Private/AssetSessionService.cpp
Engine/Source/Programs/Launcher/Private/LauncherProjectBootstrap.*
Projects/{Sandbox,ContentValidation}/
  Tools/LevelEntryPrototype.cpp                 # proposed independent proof
  Config/DefaultEngine.ini; Project.psd1; Content/Levels/
  Source/<Project>/Private/*LevelStreaming*.cpp; Tests/
Scripts/Build/                                  # explicit manifest/boot/schema dispatch
Tests/{Architecture,Integration,Validation}/    # authored catalog + wire/package/production checks
```

**Structure Decision**: Extend existing owners and parser/cooker, no new SceneManager
module, no replacement Launcher/host and no engine-framework dependency reversal.
The manager does not absorb simulation, decoding or graphics responsibilities.

Manager issuance uses an explicit scoped callback-origin record in the existing
arena/dispatcher, not just a session key or the type of the getter's receiver.
Apply the contract's per-operation matrix: candidate intents are staged, candidate
lookup/visibility cannot target peers, global trim rejects in activation, and
Configure/cleanup/outside-invocation access grants no manager authority.

## Phase 0 - Research completed

[research.md](research.md) records eight resolved decisions and alternatives,
supported by two read-only source investigations and primary Unreal/Unity references.
Key findings: existing OpenWorld same-asset calls are idempotent; current generic
Asset validation rejects kind5-to-kind5 opening edges; slot declarations/history
reset cross L4/L6; exact manager epochs need an added rule; Default/Alternate share
Common but need different new entry assets. Renaming methods or substituting a
persistent path is insufficient and potentially lossy.

## Phase 1 - Design and contracts completed

- [Data model](data-model.md): content versus runtime identity, access lifetime,
  slots/history/plan ownership, states and exact retained caps.
- [Manager](contracts/level-manager.md): one getter/type, operations, phase/error
  semantics, candidate inheritance and compatibility routing.
- [Runtime](contracts/runtime-lifecycle.md): direct-root preflight/replacement,
  dynamic stream membership, certified cleanup and independent GPU retirement.
- [Authoring/migration](contracts/authoring-and-migration.md): versioned source,
  boot/status/manifest identities, direct DEPS/closure versus residency and explicit
  migration of shared-root compositions.
- [Validation](contracts/validation.md): complete requirement/scenario/outcome map,
  both compiler graphs, real project/platform/resource evidence and precise limits.
- [Quickstart](quickstart.md): existing prerequisite/runner commands distinguished
  from future manager/migration usage; no nonexistent command claimed runnable.

## Future implementation sequencing

These are responsibility work packages, not executed source phases. The subsequent
[task graph](tasks.md#dependencies-and-execution-order) is the execution order and
includes a crosswalk where a package is split across user-story increments.

| Phase | Dependencies / concrete work | Exit criterion |
|---|---|---|
| D0 - Authority and baseline | Explicit ADR-0026 approval; synchronize architecture overview/module/dependency/lifecycle/layer docs and affected READMEs. Capture same-source 012/Legacy/PlayObjects profiles, source/catalog/resource hashes and both project behavior. | Real owner authority recorded before source; unchanged-profile baseline receipts exist. |
| D1 - Tested technical seats | D0. Add tagged Level-root values and an operational, opted-in lower-owned callback driver for prepare/commit/cancel/fresh-World opening; do not stop at Unsupported stubs. Preserve old defaults and forward the host seam through the application lease. No shared Level decoder/provider or gameplay manager yet. | Public native callbacks can execute a project-supplied root plan; Windows/Android compile and old profiles pass; application-lease forwarding is verified. |
| D2 - Two independent proofs | D1. Each project supplies its own v1-Level provider bridge with real game/codec registrations and a fixed bounded in-memory proof slot list. Select primary by AssetId, load a noninitial proof entry, selectively close and replace the World. Document common needs before shared extraction. | Both actual consumers run without a World asset or later production provider/schema/manager; fixed proof slots do not count as full dynamic-admission acceptance. |
| D3 - Format/tool/package foundations | D2. Tests first for strict v1/v2 semantics, INI/project/manifest dispatch, generic kind edges, exact DEPS/key vectors, source operations/migration dry-run and deterministic atomic closure. Implement host tooling/SceneFramework semantic additions; runtime stays parser-free. | Leaf bytes compatible; Level-root packages need zero kind-4 roots, include manual targets and pass independent golden/closure/checker tests. |
| D4 - Unified facade and history | D3. Add checked PlayLevelManager/getters, ordinary-header compilation, exact epoch/origin/ceiling validation, shared request metadata/history and default-compatible private routing. Test old-token status across travel, candidate/cleanup/thread/visitor cases. | One surface from both callers; no elevation/rebinding/global singleton; 64-record limit not doubled; both graphs/header gates pass. |
| D5 - Direct root replacement | D4. Test then implement OpenLevel/startup provider path, main-only settings, same-asset restart, all-old-population drain, preflight failure preservation, post-close failure/worldless recovery and candidate command staging. | Both real factories can open their entry Level; fresh World identities and once-only cleanup/atomic publication match V01/V05/V06/V09. |
| D6 - Dynamic streaming/preload | D5. Replace static asset declarations in queue/adapter/provider lookup with generation/admission-order mapping. Test >16 historical assets, exact/over slots/plans, round-robin, preload/discard, status eviction and final retirement. Keep World storage/extraction/backend changes separate. | Packaged undeclared targets stream by AssetId, survivors remain, root unload rejects, no historical quota/stale completions or cap increases. |
| D7 - Project migration/caller cleanup | D6. Apply reviewed mappings to distinct DefaultEntry/AlternateEntry assets per project, new INI/schema/roots and production managers/content checkers. Update ordinary examples, fixture/wire/APK/root checks and both authored catalogs. Keep compatibility declarations until every caller migrates; never delete old user content implicitly. | Both projects use only the manager for new management flow; shared Common does not collapse startup behavior; old profiles retain documented behavior. |
| D8 - Full acceptance and closure | D7. Execute Windows matrix, then Android/MuMu, fixtures/packages, four real project/platform mixed workloads and preparation/surface/reset/shutdown probes. Record timings/memory/source/profile/package bindings; reconcile all oracles/scenarios before closure. | All required observations pass in approved scope, >=100 mixed cycles/project, exact retained set and unchanged profiles; missing evidence is not Passed. |

D2 proves the newly requested abstraction, not another generic scene system.
The bootstrap path is explicit: a D1 operational native callback driver invokes
each project's own IPlayLevelContentSession bridge through the ordinary application
factory/lease. Each bridge consumes baseline-cooked kind-5 v1/technical records,
selects a main AssetId and builds its bounded initial/later proof entries in memory.
It uses public codec/configuration contracts and that project's actual game/type
registrations. No authored or cooked kind-4 wrapper is created or consumed, no
Framework Private header is included, and only EngineRuntime creates/closes Worlds.
The proof package contains a finite project-owned slot list; unrestricted packaged
AssetId admission remains D6/US4, not an assertion about the earlier bridge.

New provider callbacks/root arguments must cross every application-owned wrapper,
especially ContentSessionLease, exactly once with unchanged kind/asset/attempt and
cleanup disposition. Add a factory-to-lease-to-provider test, not just a direct
provider test. D1 does no shared semantic decoding; production provider/schema/tool
extraction waits for both proofs. New source registration follows file creation.
Serialize shared catalogs/runtime/adapter/provider and all host builds; disjoint
project proof source work may run in parallel.

## Migration and rollout controls

Keep the LevelStreaming profile; project schema/root-kind dispatch makes legacy
World-root versus new Level-root mode explicit. New source/public increments are
default-compatible until consumers migrate. Never put a Level ID into `.world`,
WorldRoots, StartupWorld or old worldAsset observation fields. Rebuild/recook explicitly
for semantic v2; preserve old kind-4/v1 compatibility fixtures and technical bytes.

Record Default/Alternate -> new entry mappings before any apply. Former unloaded
declarations become package-only additional roots. Source Worlds/shared Common
remain intact; approval to implement is not approval to delete historical inputs.
Remove/deprecate old split management APIs only after same-source caller/header/
native/profile validation; do not maintain two competing queues or new undocumented
entry points. The new Level-root examples use only the manager.

Migration is structural dry-run -> isolated staged cook/real-project codec check ->
validated plan/receipt -> guarded source apply. A host orchestration helper calls
the real project checker; WorldLevelTool never imports project registrations.
Bind new AssetIds/outputs and every input/preimage to the plan. Resume/rollback
verify per-file journal ownership/hashes and stop on concurrent edits rather than
overwriting them. An interrupted multi-file publish is recoverable, not magically
atomic. Pre-apply archive-assessor fixtures are not actual shipping APK evidence;
fresh application/APK builds and inspection occur only after project migration.

## Risks and mitigations

| Risk | Mitigation / mandatory proof |
|---|---|
| Simpler API widens permissions | Exact invocation epoch + origin identity + inherited ceiling; negative matrix V04. |
| Old same-target fast path suppresses restart | Explicit fresh-open semantics and V05 repeated-root tests. |
| Recycled slot changes ending order or stale token resolution | Monotonic admission rank/generation, session history separate from slot ownership; V07/V08/V12. |
| Opening DEPS demands all nested Levels while streaming | Separate population technical demands from package graph; V09/V15 budget census. |
| Root metadata parser succeeds but Asset rejects payload | Coordinated generic edge validation and semantic exact-DEPS tests; no L3 startup interpretation. |
| Shared Common migration loses alternate behavior | Distinct entry assets/new IDs, explicit mapping and source-preserving dry-run/apply; V14. |
| Combined staging masks per-project cap or missing APK roots | Per-project exact closure/count checks and both project APK inspections; V15. |
| Wrapper facade grows into another owner/service locator | Keep no owned state/queue/module; enforce ordinary-header and ambient-manager negatives; V18. |

Final evidence order is native Windows -> native MuMu -> production -> lifecycle ->
measurements -> isolated quickstart execution (T108) -> complete receipt/hash
reconciliation (T109) -> closure (T110). Do not finalize traceability before its
observations exist. A quickstart-discovered build-affecting correction invalidates
affected earlier receipts and requires their rerun before reconciliation.

## Workflow execution record

Sequential numbering selected 013 from the existing specs inventory. The active
spec template was resolved/copied by create-new-feature.ps1; setup-plan.ps1 -Json
resolved these absolute spec/plan paths and copied the active plan template. Their
BRANCH_NAME/BRANCH return is the logical feature key, not a Git branch switch;
actual branch remains codex/010-architecture-remediation-p1. Feature state is
persisted in `.specify/feature.json` for downstream commands.

No extension file was registered for before/after specify/plan. That workflow
created only specification/design/checklist/proposed-ADR/index documentation. It
did not create tasks, accept an ADR, update implemented authority, modify runtime/
config/content/build sources, execute native/cook/package/device tests, commit or push.
Document-quality results are separate from implementation/platform acceptance.

Design validation: requirements checklist 16/16, 24 FRs/six SCs/23 scenarios mapped
to 18 oracles; 43 local links resolve across 11 feature/ADR documents, two TOML/INI
examples parse, fences and template-marker checks pass. The existing prerequisite
script resolves feature 013 and all design artifacts without requiring tasks.
These are document checks only, not native/package/device evidence.

## Subsequent task generation (2026-11-05)

The requested speckit-tasks workflow generated [tasks.md](tasks.md): 110 unchecked
tasks, nine phases and 28 conditional parallel opportunities. P1 execution retains
story IDs in US1/US2/US3/US4/US6 order, followed by US5 (P2) and final acceptance.
US1 is a startup-only technical MVP; the task crosswalk does not count it as full
manager/travel/streaming delivery. Source remains gated by actual ADR acceptance,
authority/baseline and two-consumer prerequisites. Requirement-quality checklist
markers and accepted ADR history are unchanged; task generation ran no source,
native/cook/package/device operation and registered no before/after task hooks.

## Three-round cross-artifact review (2026-11-05)

The requester explicitly requested three review/fix loops. Each analysis pass was
read-only; the separately authorized remediation changed design/task documents
only. No implementation task/checklist marker or accepted ADR was changed.

| Round | ID / initial severity | Finding | Authorized documentation remediation |
|---|---|---|---|
| 1 | I1 / High | Pre-extraction proofs depended on later production root/provider behavior. | D1 now supplies an operational lower-owned callback driver; D2/T013/T014 use explicit independent v1 provider bridges and finite in-memory proof entries, not the later shared provider or full dynamic-admission claim. |
| 1 | C1 / High | Host-seam changes omitted the application lease/decorator path and its verification. | T011/T012 and V18 include ContentSessionLease argument/result/cleanup forwarding and a real factory-through-lease test. |
| 2 | A1 / High | Candidate/Configure permissions and origin inheritance were not defined per manager operation. | Manager contract now has an operation matrix and explicit outer-issuer scoped record; T042/T045/T048/T049 test and enforce it without global/TLS authority. |
| 2 | U1 / High | Real-codec prepublication validation and interrupted migration recovery lacked an executable, conflict-safe protocol. | Host-only staged checker orchestration, plan/input/output/checker-bound receipts, guarded apply and hash-checked resume/rollback are specified and assigned to T077-T083; actual shipping builds/APKs occur after migration. |
| 3 | I2 / High | Final traceability ran before the quickstart observations it was meant to reconcile. | T108 executes isolated quickstart scenarios, T109 performs final archived-receipt reconciliation, T110 closes; affected earlier evidence must be refreshed after build-affecting fixes. |
| 3 | U2 / Medium | Failed/cancelled associations had no explicit reclamation/current-status contract and could become a hidden historical slot quota. | Runtime/data/manager contracts and T065/T069 permit reclamation only after acknowledged drain with no newer intent, preserve terminal token history and forbid tombstones/automatic retry. |

All six findings are resolved in the documents. Round-three recheck found no
remaining actionable Critical/High/Medium issue in this review scope; this does
not constitute runtime correctness or acceptance. The proposed source gate still
requires actual affected-owner approval of ADR-0026.

Coverage remains 24 functional requirements plus six buildable outcomes (30/30),
23 scenarios, 18 oracles and 110 unchecked tasks with 28 conditional parallel
opportunities. Setup/authority tasks map to Constitution gates rather than being
unowned work. Native/compiler/cook/package/device tests were not run.

## Task Phase 1-2 execution review (2026-11-05)

The current request selects Setup and Foundational tasks T001-T020 only. T001
reviewed the full design/task context and the current native boot/callback,
application lease, arena permission and queue/history seats. The existing task
boundaries remain applicable: tagged World/Level fields preserve old meanings;
the native driver and leased forwarding precede two independent v1 project
providers; shared extraction follows both observed proofs; session history is
separated without another 64-record pool. The exact manager epoch/origin work and
production Level-v2/dynamic-admission work remain later story increments.

Document checks passed for 110 unique sequential tasks with backward-only
dependencies, requirement/outcome/scenario/oracle coverage, 60 local links across
11 reviewed feature/ADR documents and balanced code fences. These are static
document checks, not native behavior, baselines or platform acceptance.

The initial T002 approval blocker was resolved by the requester's explicit `duyệt`
to the all-affected-scope acceptance question. The actual ADR records approval and
the index records partial predecessor lineage without changing ADR-0025's accepted
body. T003 synchronizes seven architecture/module documents with accepted-but-not-
implemented ownership, the one-manager access lifetime, direct-Level roots and
dynamic admission. Existing dependencies, identity/Forge roles and limits remain.

T004's fresh Windows baseline passed all 18 selections, with unchanged revision/
BuildFingerprint and report/artifact/catalog/profile bindings in [baseline.md](baseline.md).
The failed long-output-path attempt is preserved separately, not relabelled Passed.
The requester selected MuMu `127.0.0.1:16768`, ADB port 5061, for T005 and requested
Phase 1-2 verification. T005 passed all 12 Android selections with actual native
execution and APK inspection; T006 records [verification ownership/inventory](verification-inventory.md)
without registering absent files or broadening ignores. Phase 1 is complete;
Phase 2 progress is recorded in tasks.md. Existing Feature012 evidence is not reused
as a new-feature pass.

### Two-consumer extraction gate - T016

[Actual independent proofs](prototypes.md) now pass before shared extraction:
separate Sandbox/ContentValidation v1 providers use real game/codec/configuration
registrations, zero kind-4 catalogs and fixed bounded entries to open, stream,
selectively close, replace and reopen. Host/native receipts bind actual source,
artifacts and fresh-versus-surviving identities; both compile on Android arm64.
The demonstrated common needs retain the planned L6/L4/L5/L3 owners and all caps.
No boundary revision or extra ADR review is needed. Native session history/value
work T017/T018 may proceed; full manager, Level-v2 formats, dynamic admission and
production migration/acceptance remain later phases, not delivered by the proofs.

### Foundation source/registration checkpoint - T019

The single 64-record session ledger now survives World-table reset without owning
plans or a second pool. Tagged native/provider callbacks and copied Level/main-Level/
operation observations preserve legacy World/eager meanings. Registered private
proof providers are separate from their owning Tests hosts; a boundary failure
was corrected by source placement, not a wider TestSupport/Private permission.
The real runner prepares both zero-kind-4 v1 proof packages. One complete Windows
Debug selection passes 708/708 with public/include contracts, and all changed
native/proof/provider sources compile on Android. Source/profile-bound full matrix
verification remains T020, as recorded in [foundation-validation.md](foundation-validation.md).

### Requested Phase 1-2 completion - T020

The final frozen-source matrix passed 18/18 Windows and 12/12 selected-MuMu native
selections, both platform fixture inventories, public headers/actual includes and
Android APK inspection, with both actual project proofs and unchanged resource
profiles. [Final foundation evidence](foundation-validation.md) binds every report,
source/catalog/profile/artifact/device identity and distinguishes historical attempts.
T001-T020 are checked; T021-T110 remain open. No manager, Level-v2 production format/
provider, full dynamic admission, migration or production acceptance is inferred.

## Current Phase 3-4 request (2026-11-06)

The requester has now selected T021-T052. Phase 3 implementation is in progress;
Phase 4 follows its verified checkpoint. The previous Phase 1-2 completion remains
historical. No later travel/dynamic-admission/migration/production acceptance is
claimed by this request. Existing dirty changes from Phases 1-2 are preserved.

T021-T023/T025-T030 have staged and exercised strict semantic/source/INI/project
contracts, typed generic edges and deterministic Level-root cooking. Initial
behavior-red logs are under `Saved/V013/p34-red/`; real two-project cook/independent
wire/closure results are under `Saved/V013/p34-cooker-verified/`. Final source-bound
startup and manager reports are still pending and will be recorded separately.

### Phase 3 completion - T040 (2026-11-06)

T021-T040 are complete. [US1 evidence](evidence/us1-startup.md) binds three fresh
native Debug selections (Windows and both selected MuMu project selections), both
platform fixture inventories, actual compiler/header evidence, zero-World real
codec checks and isolated direct-root/default-edit/empty/invalid startup cases.
Source/catalog/profile hashes and historical red/failed attempts are separate.
T041-T052 may now proceed. No later full operation/migration/production acceptance
or 30-selection final shipping matrix is inferred from this startup-only MVP.

### Phase 4 completion - T052 (2026-11-06)

[Final interface/access evidence](evidence/us2-manager.md) records seven passing
native selections (Windows Debug/Release/Automation and both project Android
Debug/Release selections on the selected MuMu), 16/16 Windows and 17/17 Android
fixture checks, both ordinary/public compiler graphs, actual include traces and
four actual production APK inspections. All final report/native artifact/fixture
script/include hashes and the unchanged resource profile were reconciled against
the frozen BuildFingerprint. Direct-root startup regressions pass on this source.
T021-T052 are checked; future tasks remain open. The final receipt index preserves
the precise interface checkpoint and unfinished cross-story acceptance boundaries.


## Current Phase 5-6 request (2026-11-06)

T053-T064 are verified in [US3 evidence](evidence/us3-open-level.md). T065-T076
are verified in [US4 evidence](evidence/us4-stream-level.md). Seven final native
Windows/MuMu selections and both platform fixture inventories pass on one native
BuildFingerprint with current binary/APK/compiler/log hashes reconciled.
The existing accepted ownership/caps are unchanged. Production content migration,
P2 preparation/presentation and whole-feature acceptance remain later tasks.
