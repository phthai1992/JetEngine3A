# Implementation Plan: Mesh sections, material slots and model composition

**Branch**: `codex/010-architecture-remediation-p1` | **Date**: 2026-11-12 | **Spec**: [spec.md](spec.md)

**Feature directory**: `specs/015-mesh-model-composition`.
setup-plan resolves feature identifier 015-mesh-model-composition independently
of the actual Git branch; this command does not create/switch a branch.

**Status**: Design target accepted on 2026-11-12 under
[ADR-0028](../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md).
The owner's review-and-finalize instruction is recorded there. Target authority
has been synchronized separately from existing source behavior; tasks T001–T004
still verify their ordered baseline/traceability/approval/synchronization inputs.
No implementation, measured layout-fit or native/device acceptance is claimed.

**Input**: [Feature 015 specification](spec.md), 38 FR, 30 acceptance scenarios,
nine SC; current Constitution 4.0.0 and maintained module/contracts.

## Summary

Extend the existing content/render/component path to support one mesh with
multiple sections and named material slots, per-instance overrides, and reusable
single-owner model graphs. Keep geometry shared by AssetId+ContentKey and retire
complete selections only after actual claims/pins/fences drain.

Use a separate JETCOOK3 sectioned-mesh envelope; preserve old JETCOOK1 bytes and
JETCOOK2 semantic encoding. ModelDocument uses kind6/semantic1; Level-v4 references
models and explicitly separates package membership from resident demands.
SceneFramework preflights and retains prepared definitions in the existing shared
4 MiB pool. GameFramework exposes checked runtime model creation through its own
provider seat; the existing component lifecycle still constructs and tears down
every part. Renderer expands immutable pinned selections into existing indexed
draw ranges, with one extracted item per mesh component.

Detailed choices and alternatives: [research](research.md). Field/state model:
[data model](data-model.md). Exact contracts: [contract index](contracts/README.md).

## Technical Context

**Language/Version**: C++17 on repository-selected MSVC and Android clang;
PowerShell 5.1 host/build/validation, Python for current documentation checks.

**Primary Dependencies**: Existing Core, Asset, ObjectRuntime, Application,
GameFramework, SceneFramework, World, EngineRuntime, RenderCore, Renderer and
GraphicsRHI public contracts. Existing pinned host toml++ 3.4.0, existing SHA-256/
DVAL encoders and Forge integration. No added third-party library or module edge.

**Storage**: Authored JETMESH2 .jetsrc geometry, .jetmodel + .jetmodel.meta identity
sidecar, opt-in Level-v4 TOML; generated platform cooked packages under ignored
roots. Runtime uses validated cooked bytes, bounded native arrays, one prepared
definition store and existing residency services.

**Testing**: Existing Asset/RenderCore/World/Renderer/GameFramework/
SceneFramework/WorldLevelTool suites, public compile contracts and cooker
fixtures; new Feature 015 production protocol plus negative controls. Full current
matrix is 30 native cells and two platform fixture selections; actual applicable
inventory must be enumerated again after new suites/fixtures are registered.

**Target Platform**: Windows and Android; Feature 015 acceptance scope is Windows
and Android on an explicitly selected MuMu emulator, confirmed in Session 2026-11-12.
Physical ARM64 verification is separate later work and does not block closure.
Build/native/visual/lifecycle scope is recorded separately; OS TERM/INIT,
thermal/battery and FPS are not inferred. This product clarification is not ADR acceptance.

**Project Type**: Native engine/framework libraries, Windows authoring/cooker CLIs
and two independently packaged project consumers.

**Performance Goals**: Share each unchanged geometry resource across instances;
bounded per-frame uploads and existing 128-instance upload batches. Preserve
profile ceilings, no steady-state WaitIdle, hidden queues or population clipping.
The spec defines no new FPS/hitch or whole-process memory target.

**Constraints**: 32 sections/slots per sectioned mesh; 63 model nodes plus the
mandatory owner root; 64 complete selections/claims/pins independently; same
64-file/two-shader catalog, resource pools and aggregate component/plan limits.
See [lifetime/budgets](contracts/lifetime-and-validation.md). Exact aligned layouts
on both compilers are a prerequisite to shipping, not estimated measurements.

**Scale/Scope**: 12 instances across two Levels, 100 settled create/destroy/
override/visibility/stream cycles in each real project. Material variants remain
current unlit color/texture. Import/reimport, nested models, inheritance, live
whole-model replacement, new lighting/transparency, physics/editor and automatic
draw-call consolidation remain outside scope.

## Constitution Check

*Research/design review is complete. ADR-0028 acceptance and target synchronization
are recorded; implementation must still verify task prerequisites and every
accounting, two-consumer and execution gate.*

| Principle / gate | Before research | Post-design result and proof obligation |
| --- | --- | --- |
| I — direction | Existing graph reviewed | Design pass: no new module edge; GF owns provider seat, SF implements it; L3 never consumes model/gameplay graph |
| II — Forge containment | Exact approved boundaries retained | Design pass: DrawIndexed already supports ranges; no public native types or new foundation include |
| III — Core foundational | No model policy in Core | Design pass: reuse existing result/math/ID primitives; no new generic Core service |
| IV — accepted architecture | New format/public contracts require successor | Accepted 2026-11-12 with recorded owner instruction and synchronized target authority; T003/T004 verify the record after their prerequisites, while implementation/proof gates remain pending |
| V — ownership/lifetime | Current checked scopes/pins reviewed | Design pass: retained configs, pending composition leases, non-owning refs, exact selection pins and close/drain specified |
| VI — proportional checks | Changed owners identified | Design pass: FR/SC-to-owner mapping, new cooker/production oracles, compiler layout and compatibility gates specified; execution still outstanding |
| VII — generated output | Current ignored roots retained | Design pass: author inputs are source; cook/cache/evidence output remains ignored and reproducible |
| Two implemented consumers | Existing services already have two consumers | New model shared extraction remains gated on working narrow Sandbox and ContentValidation consumers, not names or test doubles |
| Bounded aligned accounting | Normative profile not changed | Required implementation gate: prove all new metadata/native/plan/packet allocations on MSVC and Android clang; stop on failed fit |

No constitutional exception is requested. Accepting a plan or finishing a
requirements-quality checklist does not automatically accept ADR-0028.
The later explicit review-and-finalize instruction supplied acceptance. Reuse that
record for the unchanged scope; it does not bypass remaining implementation gates.

### Gates for the implementation work

1. **G0 Architecture**: Acceptance is recorded for ADR-0028 on 2026-11-12.
   Verify that record and synchronized target contracts/module docs/resource
   terminology at T003/T004 after baseline/traceability prerequisites. Do not
   request the same approval again or reinterpret old evidence.
2. **G1 Compatibility/accounting**: Compile exact layouts on both graphs; keep
   ComponentRecord<=160 B, SceneMutationRecord<=64 B, native mesh payload target
   <=4096 B and existing aggregate ceilings. Golden old keys/bytes must pass.
3. **G2 Consumer proof**: Both projects implement distinct narrow sectioned meshes
   and model graphs through the component path before extracting generic model
   preparation/creation helpers. A declaration or future test is not proof.
4. **G3 Contract correctness**: Headless corrupt-input, capacity, access, graph,
   override, generation and pin/fence tests; failure never damages a survivor.
5. **G4 Delivery**: Fresh/reproducible cook, full applicable platform inventory,
   new production mapping/sharing/lifetime evidence, then scoped closure.
   No earlier Passed report is relabeled as Feature 015 evidence.

## Project Structure

### Documentation (this feature)

```text
specs/015-mesh-model-composition/
  spec.md
  checklists/requirements.md
  plan.md
  research.md
  data-model.md
  contracts/
    README.md
    mesh-content.md
    model-authoring.md
    runtime-and-rendering.md
    lifetime-and-validation.md
  quickstart.md
  tasks.md                    # Generated backlog; task completion remains separate
Docs/Architecture/Decisions/
  0028-mesh-sections-and-model-composition.md  # Accepted target; implementation pending
```

### Source Code (repository root)

```text
Engine/Source/Runtime/
  Asset/{Public,Private,Tests}/           # envelopes/kinds/catalog/key validation
  RenderCore/{Public,Private,Tests}/      # complete selection residency/pins
  World/{Public,Private,Tests}/           # technical value storage/extraction
  Renderer/{Public,Private,Tests}/        # section draws and complete readiness
  EngineRuntime/{Public,Private,Tests}/   # writable selection facade, observations/packets
Engine/Source/Programs/AssetCooker/       # typed geometry cooker; no SF dependency
Framework/Source/
  GameFramework/{Public,Private,Tests}/   # slot mutation, checked model seat
  SceneFramework/{Public,Private,Tests}/  # model/Level-v4 decode/prepare/store
  Programs/WorldLevelTool/               # model source/identity/cook
Projects/{Sandbox,ContentValidation}/    # distinct authored content and probes
Scripts/Build/                          # merge/stage new content, same graphs
Tests/{Content,Integration,Validation}/  # fixtures, 015 protocol/catalog entries
```

**Structure Decision**: Extend these owning modules and current public/private
boundaries. Add narrow model-document/prepared-store and selection-value headers
inside their owners as needed; do not create a new module or source importer.
Proposed new files are design targets, not existing runnable paths.

## Phase 0 — Research closure

[research.md](research.md) resolves format versioning, material resolution, draw
range support, selection/pin unit, model ownership, transient-plan lifetime gap,
dependency projection, runtime creation inversion, limits and evidence scope.
No product clarification remains unresolved. Selected numeric bounds and source/
interface names are accepted target decisions; measured representation must pass
G1, and any incompatible change needs a superseding ADR.

## Phase 1 — Design closure

- [data-model.md](data-model.md): identities, fields, state transitions, charges.
- [mesh-content](contracts/mesh-content.md): JETMESH2 grammar, JETCOOK3 layout,
  keys/DEPS and exact compatibility.
- [model-authoring](contracts/model-authoring.md): Model-v1/Level-v4 semantics,
  cooking/identity workflow and demand projection.
- [runtime/rendering](contracts/runtime-and-rendering.md): public checked
  operations, host inversion, batch admission and whole-selection packets.
- [lifetime/validation](contracts/lifetime-and-validation.md): finite bounds,
  layout proof, retention reasons, FR/SC oracles and acceptance matrix.
- [quickstart.md](quickstart.md): current read-only/regression commands and
  explicitly future feature validation commands.
- [ADR-0028](../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md):
  affected owners, recorded acceptance, exact partial supersession, alternatives and removal.

Read-only cross-review by the three research agents was incorporated before
closure: distinguish logical versus resident selections; add the downward
EngineRuntime-private admission adapter instead of mutating read-only Query;
defer GPU byte/upload admission to normal progress; preserve legacy-mesh model
nodes; reject runtime mixed visual lanes; retain direct component layouts and
make new-model emit a valid pivot scaffold. These are design reviews, not
native/runtime validation results.

Admission preflight waits for required model/mesh metadata; later shading-payload
validation still happens before that payload's delivery/upload. CreateModel's
spatial graph is initial composition; project behavior added by the runtime
caller waits for owner Ready and then follows the normal later component cohort.
These distinctions preserve the existing async/readiness and lifecycle contracts.

## Delivery sequence for subsequent task generation

These are dependency-ordered work packages, not generated tasks or completed work.

1. **Architecture and proof fixtures** — G0, old byte/key baselines, counted layout
   sketches and tiny-limit controls. Public compile contracts cover all new
   ordinary headers without SF/backend includes. Keep both platforms buildable.
2. **Technical section slice with both real consumers** — new mesh encoder/
   validator, complete selections/pins, technical World value and section render.
   Supply different authored geometry in both projects; prototype their model
   graphs with existing component composition before shared model extraction.
   Verify section correctness and no geometry duplication.
3. **Semantic authoring/preparation** — Model-v1, Level-v4, exact direct edges,
   source identity operations, pure metadata/graph/selection validation and
   retained store. Reuse the verified consumer needs when extracting common
   functionality. Preserve all v1-v3 and JETSCENE1/JETCOOK1 golden vectors.
4. **Checked runtime composition and overrides** — provider bridge, held batch
   credits, prepared model refs, ordinary finite cohorts, bounded native slot
   state and atomic selection replacement. Prove stale/closing/hidden paths.
5. **Integration/accounting and new observation protocol** — independently update
   both projects, cooker/build selections and new Feature 015 assessors. Measure
   final aligned census and resource profiles; resolve failures without cap inflation.
6. **Acceptance and authoring guide** — run the applicable native/fixture matrix,
   four real production cases (two projects x Windows/MuMu), visual mapping,
   12-instance sharing, 100 settled cycles, reload/drain/shutdown and clean-cache
   repeatability. Preserve failed attempts, limitations and historical approvals.

Work on World storage, extraction and GPU residency remains separately reviewable.
Native build/validation processes sharing generated roots run sequentially.
No tasks.md, runtime source changes or platform acceptance is produced by this command.

## Complexity Tracking

No constitutional violation or exception. The new retained preparation lifetime,
tuple interpretation and persistent versions are explicit accepted architecture
targets, with remaining proof gates; no informal exception is justified.
