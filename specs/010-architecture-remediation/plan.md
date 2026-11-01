# Implementation Plan: Architecture remediation for PC and Android

**Feature**: `010-architecture-remediation` | **Date**: 2026-10-31 | **Spec**: [spec.md](spec.md)

**Status**: P1 and selected-profile P2 complete, T001-T102 checked with matching contribution/final evidence. ADR0021-0023 Accepted. MuMu accommodation approved. Physical thermal/battery and successful TSan remain unmeasured, not Passed. See closure.md and p2-acceptance.md.

**Checkout**: reused the `009-input-path` checkout with implementation branch
`codex/010-architecture-remediation-p1`; no new worktree. `.specify/feature.json`
selects this feature context.

## Summary

Resolve review R01–R15 in small, dependency-ordered changes. Repair invariant-preserving GPU/registration defects and make verification trustworthy first. Enforce object authority/domain, production input parity and numerical failure semantics next. Complete P1 with real cooked mesh/material/texture content on PC and Android. Broader World/jobs/frame-handoff/diagnostic work follows P1 acceptance. Prerequisite P2 slices are explicit rather than hidden in a renderer rewrite.

[Tasks](tasks.md) give the executable order. [Research](research.md), [data model](data-model.md), [contracts](contracts/remediation-contracts.md), [validation matrix](validation-matrix.md), [manifest consumers](manifest-consumers.md), [P1 budgets](p1-resource-budgets.md), [atomic contributions](contribution-policy.md) and [quickstart](quickstart.md) constrain implementation. The review supplies evidence; accepted ADRs supply authority.

## Technical Context

- **Language**: C++17, current MSVC v142/SDK and NDK Clang, PowerShell5.1-compatible authoring and existing FSL pipeline.
- **Dependencies**: Forge pin `7443530ef7e888771f307de74b7872becfd64450` unchanged upstream; private NativeInputAdapter under accepted ADR0019. Exact Core math aliases unchanged; no new download is authorized by this plan.
- **Platforms**: Windows x64/D3D12 Debug, Release, Automation; Android arm64-v8a API31+/Vulkan1.1+ Debug/Release. Physical native ARM64 acceptance is mandatory.
- **Storage**: authored source/config/asset sidecars; proposed generated cooked bundles and evidence. Runtime IDs are not persistent formats.
- **Testing**: C++ suites, narrowly targeted compile-pass/fail consumers, repo-shaped fixtures, both native compiler graphs, APK inspection, production input/content/lifecycle runs, workload and soak tests.
- **Performance**: finite-frame correctness, initialized bounded input collection without allocation, no device-wide waits in steady-state streaming release, bounded trace/event memory and measured World curves. T002 selects/records concrete P1 admission profiles before streaming code; T085 sets full FPS/thermal targets. See p1-resource-budgets.md; neither is a universal AAA capacity claim.
- **Scope exclusions**: generic ECS/jobs, full render graph/render thread, dynamic plugin ABI and ADR0011 World:Object stage3 are not P1 prerequisites.

## Constitution Check

Accepted architecture is synchronized with Constitution4.0.0. Approval gates are recorded; no implementation/native/device gate is marked Passed merely by this documentation change.

| Principle | Pre-research and post-design disposition |
|---|---|
| I Dependency direction | ObjectRuntime never depends on EngineRuntime; Asset never depends on Programs; Renderer never depends on World. Launcher injects lower-owned interfaces. |
| II Forge containment | The [accepted amendment](../../.specify/memory/proposals/0001-cooked-content-byte-source.md) is incorporated in Constitution4.0.0. Only its exact read-only role is authorized; T059 executable capability fixtures precede adapter implementation. |
| III Foundational Core | Math gateway unchanged; identity dispenser stays in ObjectRuntime, asset policy in Asset, view math in RenderCore. |
| IV ADR first | ADR0012–0018 are Accepted with approval evidence. Record checks are complete; implementation is still gated by task prerequisites. Later jobs/publication/retention ADRs remain future acceptance gates. |
| V Lifetime | Store authority, close epoch, domain, IO demand scope and GPU retirement are explicitly modeled. |
| VI Verification | Spec mandates native/device evidence and contribution-policy.md requires source/tests/docs to co-land. Missing hardware remains non-passing. |
| VII Generated output | Only authored documentation/context changes now; future code edits target generators/manifests, never generated projects. |

Every task leaves Windows buildable. Common/public/foundation sequences include Android compilation before completion. No task combines World storage, extraction and backend changes. Catalog has two existing generator consumers. Specific content loaders have two game consumers before generic Asset service extraction. Generic jobs require two implemented work consumers. No blanket waiver is requested.

## Accepted decision register

| Decision | Affected work | Execution gate after recorded acceptance |
|---|---|---|
| [0012](../../Docs/Architecture/Decisions/0012-restrict-object-mutation-authority.md) | R02, registration/control, finite-admission R11 | Recorded; capability/close regressions and atomic cutover required |
| [0013](../../Docs/Architecture/Decisions/0013-scope-object-identities-to-registry-domains.md) | R03 domains | Recorded; domain tests and caller migration required; World:Object excluded |
| [0014](../../Docs/Architecture/Decisions/0014-normalize-input-events-for-pc-and-android.md) | R04 | Event semantics retained; native acquisition superseded by accepted ADR0019 |
| [0015](../../Docs/Architecture/Decisions/0015-gpu-resource-retirement-and-binding-contracts.md) | R01 streaming, required R07/R08 slices | Recorded; resource-use/binding tests required before cutover; immediate ordering repair is independent |
| [0016](../../Docs/Architecture/Decisions/0016-versioned-cooked-assets-and-async-residency.md) | R06/residency | Amendment/ADR accepted; T059 fixtures and P1 budgets precede content IO |
| [0017](../../Docs/Architecture/Decisions/0017-declare-module-and-validation-catalogs.md) | R05/R13/R14 | Recorded; full consumer inventory/resolver migration before old lists are removed |
| [0018](../../Docs/Architecture/Decisions/0018-reject-invalid-runtime-time-and-view-values.md) | R12 | Recorded; NV1/EO1 oracles and complete caller/test/docs migration required |
| Accepted0021/0022/0023 | Private scheduling/access/variable-step, leased frame publication, bounded retention/export | Implemented and measured; worker0/current-thread consumption retained |

Acceptance is already recorded for0012–0018 and the amendment; do not request it again. Retain approver/date/evidence and predecessor lineage. Later decisions require their own approval. See contribution-policy.md for atomic merge units and contracts/numerical-validation.md / contracts/error-outcomes.md for the approved implementation clarifications.

## Prioritized work packages

| Order | Story and owner scopes | Deliverable | Exit gate |
|---|---|---|---|
| 0 | Engine/build/test setup | Source/tool/device baseline, P1 resource caps and corrected input evidence | Profile/fixture provenance and gaps recorded honestly |
| 1 | US1 P1 build/architecture/test | Validator repairs; catalog/graph/private checks and inventory | Fixtures, real APK inspection, complete platform inventory |
| 2 | US2 P1 runtime/renderer | Wait-before-destroy, wait failure, numerical rejection | x64/ARM64 regression and real graphics lifecycle |
| 3 | US3 P1 ObjectRuntime/runtime | Restricted access, close capability, one binding/domain IDs | Compile guards and transition/shutdown/reset tests |
| 4 | US4 P1 Application/host/Project | Maintained event source, normalized commitment, touch consumer | Actual source→commit→consumer traces on both devices |
| 5 | US5 P1 content/RHI/render/cooker/Projects | Runtime-owned service and World scopes, cooked content, bindings/retirement, two projects, >128 batching | Real lifecycle/cancellation and all P1 caps verified on both platforms |
| P1 checkpoint | All above | [Matching evidence ledger](validation-matrix.md) | Every applicable required PC and Android leg Passed |
| 6 | US6 P2 World/runtime/profiling/build | Efficient traversal/release, bounded tracing, measured access/jobs/frame design | Accepted focused designs, native parity, sustained workload results |

This is integration order, not a ban on independent research/test authoring. R01's short repair must not wait for catalog migration or streaming. US4 foundation proof may proceed during US2/US3 reviews. US5 design can proceed, but broad P2 implementation waits for P1 acceptance. No hardware means continue independent P1 work while leaving device tasks and milestone open.

## Finding coverage

| Finding | Story and resolution | Boundary |
|---|---|---|
| R01 | US2 ordering; US5 retirement | Correction separate from new RHI lifecycle |
| R02 | US3 restricted clients/close access | ADR0012 |
| R03 | US2 duplicate guard; US3 domain | Existing promise first; ADR0013 later |
| R04 | US4 real normalized events | Corrected source premise; ADR0014/proven pin |
| R05 | US1 fixtures/APK/inventory | Repairs first; ADR0017 for new tooling contracts |
| R06 | US5 cook/content/residency | ADR0016/amendment |
| R07 | US5 minimal mesh/material RHI | ADR0015; advanced capabilities deferred |
| R08 | US5 batching; US6 frame handoff | ADR0015 now; separate publication ADR later |
| R09 | US6 World algorithms | No ADR if public/lifecycle unchanged; escalate otherwise |
| R10 | US6 task/access/tick design | New accepted ADR, two real consumers |
| R11 | US3 no resurrection; US6 latency | ADR0012 now; future async destruction decision if needed |
| R12 | US2 finite protection/result semantics | Explicit prerequisite exception; ADR0018 for public changes |
| R13 | US1 common catalog; US6 maintenance | ADR0017 |
| R14 | Setup correction; US1 owner reconciliation | No silent accepted-decision changes |
| R15 | US5 minimal resource counters; US6 bounded trace | Separate retention ADR before altering trace contract |

Small-contract coverage: borrowing/control/registration in US3; generation overflow in US3/US5/US6; math initialization/encoding in US2/US5; bindings/invalid commands/error domains in US5; tick cadence in US4/US6; persistent type schema only with a real consumer and separate decision; public-header compatibility in US1 and every story.

## Validation policy

[Validation matrix](validation-matrix.md) separates applicable mandatory, conditional and non-passing legs. Host/input commitment suites currently Windows-only need Android native targets/runner; do not pretend they already exist. Add them through the accepted inventory/tooling scope and reuse the existing math/World harness patterns.

Native device evidence identifies revision/dirty fingerprint, APK or native binary hash, configuration, serial, OS/API, native ABI and GPU capabilities. Surface resume passes only with exact existing term-window marker and correlated recreation; bounded attempts without recreation are Inconclusive. Visual evidence needs actual observation or a validated capture oracle, never an unobserved `Passed` flag.

Input/content tests include interruption and cancellation while work is active. APK Debug/Release inspection remains separate from execution; Release retains diagnostic exclusions. Native CPU harness and APK runtime are distinct artifacts.

## Project Structure

Documentation now: accepted ADR/amendment records, synchronized authority, this feature family and the seven finding corrections. The document-governance checker is synchronized; production/runtime/generator source is unchanged.

```text
Scripts/Build/JetEngineModules.psd1          proposed common metadata
Tests/Validation/                           proposed runner/inventory/schema
Engine/Source/Runtime/{Application,ObjectRuntime,EngineRuntime}/
Engine/Source/Runtime/{GraphicsRHI,ForgeBackend,RenderCore,Renderer}/
Engine/Source/Runtime/Asset/                 after amendment/ADR0016
Engine/Source/Programs/AssetCooker/           after ADR0016
Engine/Source/Programs/Launcher/Private/FoundationHost/
Projects/{Sandbox,ContentValidation}/        game-owned content and selection
Engine/Source/Runtime/World/                P2 internal algorithm changes
```

Use owning Public/Private/Tests conventions. Native IO/backend types remain contained; test hosts never ship.

## Complexity and risks

No constitution waiver is assumed. Content IO is authorized only within the accepted narrow amendment. Current IInput cannot satisfy the desired event contract; selecting/proving a maintained revision remains a real prerequisite. Hardware and reference budgets are execution inputs, not hidden assumptions marked Passed. A new platform IO boundary or altered foundation scope needs revised governance, not an improvisation during implementation.

No calendar estimate or universal FPS claim is offered before foundation availability and reference-hardware measurement; the seven design approvals are already recorded. Reassess with measured consumer workloads. All independent fixes/design preparation can progress while a dependent acceptance gate remains pending.

## Accepted no-fork migration

ADR0019 records the repository owner's explicit acceptance of NativeInputAdapter.
T044/T046 now prove/revalidate private native adapters on the original upstream
pin, replacing the former maintained-foundation gate. No input contract rollback
or loss of source-independent P1 work is authorized. Old fork experiments are
historical; repeat native producer/negative-control and host/surface regressions.
The requester-selected Android target is MuMu, labelled with its native bridge.
