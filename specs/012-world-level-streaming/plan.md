# Implementation Plan: Authored Worlds and Additive Levels

**Branch**: `codex/010-architecture-remediation-p1` (actual existing checkout)  
**Date**: 2026-11-03 | **Spec**: [spec.md](spec.md)  
**Workflow feature key**: `012-world-level-streaming`  
**Input**: User explicitly requested speckit-specify and speckit-plan for feature 012,
documentation only, preserving the agreed INI/TOML and additive-Level direction.

**Status**: Implementation T001–T113 complete, reconciled 2026-11-05;
acceptance closed in the owner-approved Windows/MuMu scope.
[Foundation validation](foundation-validation.md),
[US1 evidence](evidence/us1-startup.md) and [US2 evidence](evidence/us2-additive.md)
record the two-consumer foundations, shared authoring/deferred startup and
additive/selective-close delivery with actual Windows/MuMu/native/header/package
receipts. US5 resource/package and Windows/MuMu GPU/fence observations are recorded in
[US5 evidence](evidence/us5-resources-packaging.md). [US3 evidence](evidence/us3-preload-visibility.md)
records completed preload/visibility; [closure](closure.md) records final Windows/MuMu acceptance and unobserved physical/OS-window limitations outside its scope.

**Task generation**: The subsequent explicitly requested speckit-tasks workflow
produced [tasks.md](tasks.md): 113 tasks, all initially unchecked. Current execution
is recorded by the task checkboxes; Phase 2 behavior is outside the setup request.

**Three-round review**: [analysis.md](analysis.md) records eight resolved document
findings and the final clean cross-artifact/DAG/coverage scan. No source authority
or implementation completion is implied.

## Summary

One native World contains one persistent Level and independently loadable streamed
Levels. INI configuration selects the initial World. A TOML World document saves
composition; separate Level documents save configured PlayObjects. Tools resolve
AssetIds and cook deterministic binary data; no source parser runs in the game.

Keep native World/entity ownership, one session ObjectTable, explicit codecs,
checked PlayLevel/PlayWorld borrows and the existing five object hooks. Add
per-Level publication, generation-qualified requests, selective cleanup and
bounded resource demands/packet pins. Initial deferred startup publishes all
required content together; later additive activation preserves the current World.
Legacy/PlayObjects retain eager startup through compatible root-Level adapters.

Unreal informs responsibilities, not machinery. No additional simulation World,
UObject/reflection/GC, generic components, editor, partitioning or source importer.

## Technical Context

**Language/Version**: C++17 with existing Windows MSVC and Android NDK/Clang graphs.
Host-only toml++ v3.4.0/MIT, TOML 1.0.0, unreleased syntax disabled. Existing native
exception boundaries remain; pure decoder failures and author exceptions become
explicit results. No language RTTI or new ClassInfo/ObjectId layout.

**Primary Dependencies**: World/EngineRuntime technical scopes/sequencing;
GameFramework authoring and Host-owned provider interfaces; SceneFramework schema/
codecs/plans; Asset catalog/bytes; RenderCore/Renderer explicit residency/packet
obligations. Framework-owned WorldLevelTool consumes Framework/Asset contracts.
Engine AssetCooker does not gain a Framework dependency. No new Foundation role.

**Storage**: Authored INI/TOML/.meta, immutable counted boot/catalog values,
JETCOOK2 World/Level payloads with canonical value bodies. Existing JETCOOK1
technical content remains readable. Object/instance/request identities are runtime
values only. No database, dynamic plugins or runtime serialization of live memory.

**Testing**: [26 validation oracles](contracts/validation-contract.md), native/headless
lifecycle/format/request/resource tests, public-header/architecture guards, separate
Windows/APK content inspection and real rendering/fence/surface evidence. Test
commands are specified in [quickstart.md](quickstart.md) as future implementation
recipes, not represented as executed acceptance.

**Target Platform**: Windows x64 Debug/Release/Automation and Android arm64
Debug/Release using the existing selected native toolchains. Emulator/MuMu results
remain distinguished from physical-device evidence. Host tools build on Windows;
Android runtime has no TOML/PowerShell/source parser dependency.

**Project Type**: Native engine/library plus Framework host tooling and two
independent project compositions, all behind an opt-in LevelStreaming profile.

**Performance Goals**: Bounded admissions and no blocking source import/busy-wait
in frames. Measure transition duration and actual current/peak memory, not an
unmeasured FPS/hitch guarantee. One bounded activation batch per transition;
incremental construction and automatic spatial streaming are excluded.

**Constraints**: 16 declared slots including persistent, <=4 required initial
slots, <=4 retained preparation owners including activation/cancellation, 64
operation records and 4 MiB total plan/config/boot storage reserved from current
asset CPU allowances. Preserve aggregate 2048 objects/pending, 4096 commands,
128 types, 4 MiB Framework metadata, 8 MiB requested native object bytes,
64 KiB/object, 64 arena slots/tuples/catalog nodes, 32 Asset scopes/1024 demands,
two shaders and existing GPU/IO/packet bounds. No per-Level budget multiplication.

Schema-2 LevelStreamingCookSources selects project-owned technical input sets.
Optional AssetCooker --asset-set namespaces prevent output clobbering; legacy
CookSource/output bytes remain unchanged. Merge the selected closure and compile/
stage every deduplicated shader recipe within existing 64-file/two-shader caps.

**Scale/Scope**: Five user stories, 21 acceptance scenarios, 22 requirements and
six measurable outcomes; Common/RoomA/RoomB authoring/load/preload/unload in both
Sandbox and ContentValidation, >=100 transitions and >64 historical tuple
combinations under the same bounded package catalog.

## Constitution Check

### Before Phase 0

| Principle/gate | Disposition |
|---|---|
| I: downward dependencies | Pass for proposal: L5 technical groups, L6 semantics, lower-owned public provider callbacks; no Engine -> Framework/Private edge. |
| II: Forge/math boundary | Pass: unchanged private cooked-byte adapter and exact Core math gateway; no host-source writes in Runtime. |
| III: foundational Core | Pass: no scene/config parser or gameplay lifetime service moves into Core. |
| IV: ADR authority | Design may proceed as Proposed; dependent source requires accepted ADR-0025. User requested documents only. |
| V: ownership/lifetime | Research explicitly resolves native group identity, candidate publication, cancellation, selective close, root borrow and resource pin lifetime. |
| VI: verification | Native/headless, wire, resource, packaging and production oracles are required, not claimed complete. |
| VII: generated output | Only planning docs/feature state and Proposed ADR written; future generated content stays disposable/ignored. |
| Two-consumer rule | Concrete project-owned consumers precede shared SceneFramework/WorldLevelTool extraction. |

No constitution exception is proposed. Existing coarse shared_ptr GPU-store pins
are recorded as a source gap, not precedent to introduce reference-count ownership.
The new contract requires explicit uniquely owned service/token obligations.

### After Phase 1

Pass for the documentation/design package: [research](research.md),
[data model](data-model.md), [source](contracts/authoring-format.md),
[cooked](contracts/cooked-content.md), [gameplay](contracts/gameplay-api.md),
[runtime](contracts/runtime-integration.md), [resources](contracts/resource-lifetime.md)
and [validation](contracts/validation-contract.md) resolve the research decisions.
There are no unresolved user clarification markers or architecture exceptions.

**Execution authority update**: ADR-0025 was accepted 2026-11-03 for every
affected scope. It narrowly covers ADR-0007 synchronous opening, ADR-0024
Level/publication/cleanup/cache extensions and ADR-0016 formats/catalog/scoped
demand lifetime, preserving identity, apply authority and ADR-0015/0021/0022/0023
guarantees. T003 synchronized authoritative module/lifecycle boundaries before
source work; T004 baselines precede T005/T006. Acceptance does not satisfy the
later two-consumer, runtime, resource or device-evidence gates.

## Project Structure

### Documentation (present after this workflow)

```text
specs/012-world-level-streaming/
├── spec.md
├── plan.md
├── tasks.md
├── research.md
├── data-model.md
├── quickstart.md
├── checklists/requirements.md
└── contracts/
    ├── authoring-format.md
    ├── cooked-content.md
    ├── gameplay-api.md
    ├── runtime-integration.md
    ├── resource-lifetime.md
    └── validation-contract.md

Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md
.specify/feature.json
```

tasks.md was generated by the subsequent speckit-tasks workflow, not by specify
or plan. No artifact in this tree claims runtime implementation completion or ADR
acceptance.

### Planned source structure (not created here)

```text
Engine/Source/Runtime/World/              # native Level groups/entity eligibility
Engine/Source/Runtime/EngineRuntime/      # generic prepare/status/safe-point control
Framework/Source/GameFramework/          # PlayLevel, dispatch and Host provider seats
Framework/Source/SceneFramework/         # schemas/codecs/immutable plans
Framework/Source/Programs/WorldLevelTool/ # private host TOML/INI parser and cooking
Engine/Source/Runtime/Asset/              # counted catalogs/versioned envelope
Engine/Source/Runtime/RenderCore/         # scoped claims/residency/explicit resource pins
Engine/Source/Runtime/Renderer/           # value packets and qualified observations
Engine/Source/Programs/Launcher/          # boot/source requirements and ready receipts
Projects/<Project>/Config/DefaultEngine.ini
Projects/<Project>/Content/Worlds/*.jetworld[.meta]
Projects/<Project>/Content/Levels/*.jetlevel[.meta]
Scripts/Build/                           # shared graph, merged cook and PC/APK staging
Tests/                                  # native/header/integration/resource evidence
```

**Structure decision**: Extend existing module owners, fill the already planned
SceneFramework boundary and put scene-semantic host tools in Framework. No second
production launcher, generic component module or Engine dependency on Framework.
Only future native group bookkeeping belongs to World; gameplay codecs do not.

## Phase 0 - Research completed

Two read-only research agents investigated lifecycle/access and content/resource
integration. [research.md](research.md) records decisions, alternatives and source/
primary-document evidence for all ten topics: conceptual layering, parser pin,
config/package selection, provider ownership, startup/publication, requests/close,
codecs, wire/catalogs, residency and aggregate budgets. No implementation runs
were used to label the feature accepted.

Key source gaps that the design addresses are whole-World publication/FailStep/
Unbind, per-object Start exposing Ready too early, a fixed three-file catalog,
append-only World tuples, GPU caller-scope substitution, World-only feedback
validation and coarse whole-store packet ownership.

## Phase 1 - Design and contracts completed

- [Data model](data-model.md): source/instance/request entities, ownership, state
  transitions, checked view expiry, concrete bounded defaults.
- [Authoring contract](contracts/authoring-format.md): strict source schemas,
  identity, narrow INI, packaging roots, codecs, canonical source/tool interface.
- [Cooked contract](contracts/cooked-content.md): exact v2 envelope/value encoding,
  scalar vectors, content keys/closure and legacy catalog bridge.
- [Gameplay contract](contracts/gameplay-api.md): receipt/status matrix, explicit
  Level creation, candidate/cleanup restrictions, visibility and ending causes.
- [Runtime contract](contracts/runtime-integration.md): initial versus additive
  lifecycle, per-slot arbitration, worldless recovery and safe release.
- [Resource contract](contracts/resource-lifetime.md): scoped CPU demand, reusable
  lower-owned residency claims/pins, real fences and profile accounting.
- [Validation/quickstart](quickstart.md): 26 oracles, complete FR/SC/scenario mapping,
  existing metadata check and clearly conditional future executable recipes.

### Review corrections incorporated

| Finding | Resolved rule |
|---|---|
| Preload could select unsupported Active -> Loaded | Minimum residency: no downgrade, coalesce pending Active, reject pending unload. |
| Failed desired state could repeat constructors every frame | Failure latches revision; explicit new request required; superseding accepted revision may proceed after acknowledgement. |
| Worldless startup had no game recovery/status path | Session OnFrame has status/diagnostics/OpenWorld permission in safe Preparing/Failed. |
| Per-object Ready leaked a partially activated Level | Both object readiness and whole-Level publication required; later Pending children stay Pending. |
| Ready notification timing/failure unclear | After cohort Start/settlement, before publication, candidate restrictions, latched attempt; failure rolls back. |
| Inert copied views appeared to pin source destruction | Sessions/providers/work drain; supported native borrow ends at root destruction. |
| Stable index order did not guarantee fairness | Rotating round-robin cursor; one activation batch per transition. |
| Activation-held plans escaped four-plan cap | Count every retained preparation owner through actual release, including activation/cancellation. |
| Typed construction incorrectly grouped with pure decoders | Only validate/decode/dependency functions are pure; construction is admitted owner-thread work. |
| Warm-cache reclamation lacked a precise final oracle | Final trim/drain leaves exact Common fixture set; bounded warm reuse tested separately. |

### Workflow execution record

Resolved active spec/plan templates through the repository override stack.
speckit-specify reused the explicit 012 directory, updated spec and its 16-item
quality checklist, and persisted .specify/feature.json. Before/after specify hooks
were absent. speckit-plan ran setup-plan.ps1 -Json; it correctly found the existing
plan without overwriting it and returned the 012 paths. Its BRANCH value is a
logical feature key; actual Git branch remains codex/010-architecture-remediation-p1.
Before/after plan hooks were absent. During specify/plan, no branch/worktree/tasks/
source build or implementation command was created/run. The subsequent tasks
workflow generated only the task list and synchronized its document references.

## Future delivery sequencing

These are design milestones for a later tasks workflow, not checked implementation:

| Phase | Prerequisites and output | Exit oracle |
|---|---|---|
| Authority/baseline | Review/accept ADR; synchronize accepted boundary docs; record old profile baselines. | No unreviewed cross-module source; old behavior reproducible. |
| Concrete consumers | Independently implement project-owned file/population/level prototypes with public APIs before generic extraction. | Both real projects establish the reusable need. |
| Native lifetime | Technical Level groups, generic sequencing, default root compatibility and selective managed dispatch/access. | V05..V16, V22..V26 headless and both compiler graphs. |
| Resource/catalog | Versioned counted content, scoped CPU demands and explicit shared residency/packet/fence obligations. | V17..V21; no append-only historical quota. |
| Shared authoring | Extract SceneFramework/host tools/codecs; strict source/INI/dependency/golden formats and starter creation. | V01..V04, V09..V13, V19 with real registry content check. |
| New composition | Explicit LevelStreaming profile/boot/readiness and isolated PC/APK packaging in both projects. | Common survives additive RoomA/RoomB load/unload; whole-World travel replaces it; complete package closure and unchanged legacy profiles. |
| Acceptance/closure | Full native/production/surface/resource matrix and measured timings/memory; record actual external limitations. | SC-001..SC-006, no fake device/fence/thermal claim. |

Every later task leaves Windows buildable; public/native changes also compile on
Android before sequence completion. Do not combine entity storage, extraction and
GPU backend work in one task. Generate tasks only after design review; implement
only under accepted authority and a separate user instruction.

Resource-code readiness and device evidence are separate scheduling gates. P2
preload/visibility can proceed after US4 safety and US5's T087 code checkpoint,
without waiting for T095 device observations. T095 remains mandatory for final
traceability/closure; unobserved native/device/fence legs remain uncompleted.

## Implementation execution — Phase 1 setup (2026-11-03)

This execution covers tasks.md T001–T006 only. It is separate from the completed
research/design phases above. T001 reviewed the complete design/task graph and
current public contracts/catalogs; its requirements/ownership result is clean
after the following setup corrections:

| Finding | Source observation | Resolution |
|---|---|---|
| Host parser capability needs an executable graph boundary | ResolveJetEngineBuildGraph.ps1 currently accepts only FoundationMath/FoundationBackend/FoundationHost capabilities. A new capability in JetEngineModules.psd1 alone would reject every graph. | T005 includes resolver support and test-first host acceptance/Runtime and ordinary gameplay rejection checks, retaining the pinned host-only configuration. |
| Prototype registration precedes its source inputs | The graph requires nonempty target sources, while the four project prototype files do not exist yet; T007/T008 previously appeared to create them after T006 registration. | T006 creates minimal buildable project-owned harness inputs first, then registers them; saved-population behavior/proof still belongs to T007–T009. |

The current GameFramework Host/source seam remains a graphics-free, explicitly
owned application borrow; the current Asset catalog is still three fixed files,
and WorldContext/managed dispatch still open/publish the whole World. The planned
extensions remain governed by ADR-0025, rather than being treated as implemented.
No source, build catalog, accepted architecture or checklist marker changed in T001.

Review confirms the I–VII compliance table and all FR/SC/scenario/oracle mappings;
the baseline ancestor T004 -> T005; both project proofs before shared extraction;
and resource-code readiness T087 separate from final device evidence T095.
The existing .gitignore covers authored C++ tooling outputs, generated project
roots, temporary files, logs and local environment files; no additional ignore
file is required by this setup. No extension hook file is present.

**Authority update**: the owner explicitly approved ADR-0025 for all affected
scopes on 2026-11-03 and requested T002–T006. The actual ADR/index record that
evidence; T003 synchronized the six named authoritative boundary documents.
T004 captures same-source baselines before T005 vendoring and T006 registration.
Native/header receipts and production/device availability are not supplied by
documentation checks. Phase 2 behavior/generic SceneFramework extraction remain
outside this setup request.

## Complexity Tracking

The task set now includes its own I–VII/two-consumer constitution compliance
check with concrete gates; the accepted constitution is unchanged. Codec output/
scratch uses charged PlanDecodeContext ownership, and the wire contract separates
exact direct DEPS from recursive package closure. No constitution violation or
exception is assumed. Extra Level scope, deferred
startup and reusable resource lifetime are accepted target boundary changes whose runtime implementation remains
pending, not a private refactor or work completed by feature011.

## Phase 1 setup verification (2026-11-04)

All six setup tasks are checked. [Baseline](baseline.md) and [final setup validation](phase1-validation.md) bind actual source/profile/catalog/compiler results and preserve raw device-gated Android outcomes. The new target capability keeps parser bytes/flags private to Windows host tools, while native-only graphs do not require inactive host inputs. Both real-game smokes and host parser suites are separate verification targets. No shared scene extraction or Phase 2 behavior was implemented.

## Phase 2 foundation verification (2026-11-04)

All 20 foundation tasks are checked after concrete two-project proof and same-source Windows/Android native/header/profile matrices. [Foundation validation](foundation-validation.md) records source and unchanged resource-profile hashes, MuMu provenance, failure/retry dispositions and staged root residency/deferred-seat limits. T027 onward is not implemented by this checkpoint.

## Phase 4 additive verification (2026-11-05)

T051–T064 are checked after native/managed/provider probes, both independent real
project consumers, Windows Debug/Release/Automation and Android/MuMu Debug/Release,
old-profile regressions and generated-output/source/cook verification. The native
matrix passes 7,620/7,620 cases; source/resource-profile/artifact identity is bound
in [US2 evidence](evidence/us2-additive.md). One World remains Playing through
additive candidate publication and selective DeferredRelease. Public World recovery,
preload, exhaustive safety and physical resource acceptance remain outside Phase 4.

## Phase 5 recovery verification (2026-11-05)

T065–T078 are complete. [US4 evidence](evidence/us4-recovery.md) records safe local
failure, candidate intent buffering, shared bounded history, cancellation
acknowledgement, session-only recovery, saved-World preflight and explicit retained
cleanup retry. Windows/MuMu native/header/profile matrices pass 6,801/6,801 cases;
Windows/Android fixtures pass 12/12 and 14/14. The resource profile is unchanged.
Resource, preload and final physical/GPU/fence/surface gates remain later tasks.

## Phase 6 resource/package verification (2026-11-05)

T079–T095 are complete. [US5 evidence](evidence/us5-resources-packaging.md) records
scoped definition/upload work, typed sharing, exact pin/serial lifetime, bounded
slot reuse/final trim, unchanged reservations, deterministic atomic packages and
actual codec checks. Eleven native rows pass 6,976/6,976 cases; fixtures pass
15/15 Windows and 16/16 Android. Four actual project/platform production cases
pass 120 cycles/81 combinations and real fence/upload probes. MuMu display
generations requalify 2 -> 3; physical/OS native-window loss remains Open.
P2 and final contribution acceptance are separate unfinished phases.

## Phase 7 preload/presentation verification (2026-11-05)

T096-T105 are complete under accepted ADR-0025. L4 owns minimum target and
acknowledged cancellation arbitration; L6 retains immutable plans and checked
authoring; L5 commits queued presentation gates at WorldTransition. [US3 evidence](evidence/us3-preload-visibility.md)
records 16 same-source native selections and both platform fixtures, exact
constructor/hook/update invariants, unchanged caps and explicit MuMu provenance.
The code reuses existing PreparedLevel ownership and checked state resolution.
Full contribution acceptance remains T106-T113.

## Phase 8 cross-cutting verification (2026-11-05)

T106-T113 are complete. [Final traceability](evidence/traceability.md) records
30 same-source native/profile selections (19,626/19,626 cases), all compiler/header
and selected APK gates, Windows/Android fixtures, four real 120-cycle/81-combination
production workloads and eight preparation-time reset/surface/shutdown captures.
[Timings/memory](evidence/performance-memory.md) explicitly distinguish high-water
counters from sampled maxima; the resource profile is unchanged. [Closure](closure.md)
records the requester's explicit MuMu-only Android acceptance clarification and
closes T113. Physical/OS TERM/INIT remain unobserved limitations, not required
acceptance legs or Passed tests for this delivery.
No accepted ADR history, requirement-quality checklist or generated source is rewritten.
