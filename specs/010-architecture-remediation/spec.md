# Feature Specification: Architecture remediation for PC and Android

**Feature context**: `010-architecture-remediation` | **Created**: 2026-10-31

**Status**: P1 and selected-profile P2 complete, T001-T102 checked with matching contribution/final evidence. ADR0021-0023 Accepted. MuMu accommodation approved. Physical thermal/battery and successful TSan remain unmeasured, not Passed. See closure.md and p2-acceptance.md.

**Working checkout**: reused the `009-input-path` checkout; implementation is on
`codex/010-architecture-remediation-p1`. No new worktree was created.

**Input**: Resolve the architecture review, prioritize P1, treat PC and Android as primary targets, and draft ADRs before implementation.

## Scope

This is the remediation feature's authoritative spec/task family. It covers review R01–R15, with independently buildable slices and a P1 milestone before broad P2 work. Accepted decisions are ADR0012 through0018; accepted content-IO authorization is incorporated in Constitution4.0.0. Foundation capability, executable fixtures and device evidence remain required before their dependent implementation/closure. Preserve accepted layering, explicit ownership, the exact math gateway, Forge containment and the two-consumer rule.

The P1 milestone includes minimum binding/resource/capacity work required for real content, even though those prerequisite aspects appear as P2 in the review. It also includes the small R12 numeric safety repair because a NaN-contaminated World would invalidate input/content acceptance. This is an explicit dependency exception; it does not promote general jobs, render graph, ECS, editor, networking or a renderer rewrite into P1.

## User Scenarios and Testing

### User Story 1 — Developers and agents can trust verification (Priority: P1)

The runner checks the actual common module graph and expected suites on both platforms. Android package inspection reaches the APK. Invalid private includes and declarations cannot pass because of comments.

**Independent test:** run valid/invalid repository-shaped fixtures, omit a required suite deliberately, and inspect real Debug/Release APKs. Every invalid case fails for its intended rule, without requiring a GPU for fixture tests.

**Acceptance:** declared test inventory equals observed execution; missing/Deferred/Inconclusive required evidence is non-passing; Windows does not probe Android tools; device reports identify the matching artifact and native ARM64 silicon.

### User Story 2 — GPU unload and invalid numbers cannot corrupt a session (Priority: P1)

Resize/surface recreation cannot destroy in-flight pipelines. Invalid time or viewpoint parameters do not contaminate World/frame state.

**Independent test:** fake graphics asserts wait-before-destroy, including wait failure; numeric regressions cover NaN/Infinity/overflow/singular views; real PC/Android lifecycle runs validate the production backend.

**Acceptance:** invalid time leaves committed input/time/counters untouched; invalid view is skipped explicitly; valid reverse-Z/non-uniform-scale cases remain correct; no native resource is released before completion.

### User Story 3 — Game consumers cannot violate object lifetime authority (Priority: P1)

Games can create/resolve/request destruction but cannot flush or mint same-store apply authority. Legitimate world-close cleanup remains available through an expiring capability. Handles from another table or replaced session cannot alias new objects.

**Independent test:** negative compile consumers; copied-expired/foreign/wrong-thread capability tests; cross-table identity and duplicate-registration tests; transition, shutdown and failed-start lifecycle tests.

**Acceptance:** one instance has one owner binding; release rejects creation before factory side effects; drain covers finite admitted objects without claiming fixed destructor CPU duration; `World : Object` stage 3 remains out of scope.

### User Story 4 — Production input behaves correctly on both platforms (Priority: P1)

Keyboard, mouse and touch produce ordered, timestamped engine events and immutable committed snapshots, including short transitions, contact cancellation and interruptions.

**Independent test:** identical event scenarios on x64/native ARM64 plus production-producer traces and interaction on actual PC and Android hardware.

**Acceptance:** two contacts, lift/new contact zero delta, down/up within one tick, overflow, focus/key-up and surface recreation are correct. The actual pin already maps touch DOWN/UP to MOUSE_1; do not perpetuate the review's corrected mouse-only premise. No synthetic-only test closes production input acceptance.

### User Story 5 — Projects load real content without editing engine implementation (Priority: P1)

Two independently buildable projects select cooked mesh/material/texture content by AssetId. Runtime loads platform bundles asynchronously, pins frame resources and unloads safely when Worlds/sessions end.

**Independent test:** cook, package, load, display, cancel, evict and recreate surface on both platforms; build Sandbox and a small external-style `Projects/ContentValidation` project against the same engine sources/libraries.

**Acceptance:** Renderer/ForgeBackend/Launcher generic implementation no longer names Sandbox content or types; a generated project composition unit selects the game factory. More than 128 drawables render via bounded upload batches, not dropped scene items. Android loads bundled bytes through an approved adapter; source/import/cook code never enters shipping runtime.

### User Story 6 — Scaling and maintenance have measurable gates (Priority: P2)

World traversal/release, diagnostics and frame/task work scale with declared workloads; module documentation and reports give an agent the correct owner, contract and command.

**Independent test:** benchmark sparse/dirty/deep/bulk-release workloads and long sessions on reference PC/Android hardware; compare results at the same revision/configuration and workload seed.

**Acceptance:** World scratch is reusable; mass release no longer performs a full slot scan for every released entity; bounded diagnostics preserve required acceptance evidence. Jobs/frame handoff and diagnostic retention changes get a focused accepted ADR before implementation. Two real consumers justify any generic scheduler/component mechanism.

## Requirements

- **FR-001**: Every implementation slice leaves Windows buildable; common/public/foundation changes compile and link natively for Android before sequence completion.
- **FR-002**: Windows supports Debug, Release, Automation; Android supports arm64-v8a Debug/Release, API 31+, Vulkan 1.1+ per existing baseline.
- **FR-003**: Use the requester-authorized MuMu exception recorded in validation-matrix.md, including its approved P2 process/frame/GPU/memory accommodation. Never label translation as physical native ARM64, infer physical thermal/battery behavior, or replace actual device scenarios with a build or synthetic producer.
- **FR-004**: Tests are mandatory and proportional. Each bug regression fails on the pre-fix behavior; negative compile tests must prove forbidden authority is absent, not merely that a misspelled program fails compilation.
- **FR-005**: Accepted ADR precedes every listed public lifecycle/threading/format/module/capability change. ADR0012–0018 approval is recorded and must not be requested again; later-scope proposals still require acceptance. Source/test/documentation merge units follow contribution-policy.md.
- **FR-006**: R01 wait-before-destroy and R03 duplicate guard may land as invariant-preserving repairs before broader ADR acceptance; public numeric result/fallback changes depend on ADR-0018.
- **FR-007**: Object client access, apply authority, registration scope, destruction/shutdown rules and identity domain follow ADR-0012/0013 after acceptance.
- **FR-008**: Input uses complete events/baselines through the approved private host; accepted ADR0019/0020 select private native SDK adapters on the unmodified upstream host, with actual PC/Android capability traces before acceptance.
- **FR-009**: Verification enumerates all required suites, detects governed dependency/private edges and binds evidence to exact artifacts/source; generated build outputs remain disposable.
- **FR-010**: Asset identity, cooked format, platform variants, async states/cancellation and CPU/GPU residency have explicit owners. EngineRuntime creates/injects the session service, issues/closes World demand scopes and drains completions before teardown according to contracts/asset-session-lifecycle.md. Runtime IDs never become serialized asset identifiers.
- **FR-011**: Resource invalidation and physical GPU release are separate; commands/layouts do not embed one project or SceneSrt semantics in backend translation.
- **FR-012**: Constitution4.0.0 and ADR0016 authorize only the exact private cooked-byte role. Approval is recorded; T059 executable boundary/governance verification must still pass before adapter implementation.
- **FR-013**: Findings R01–R15 and small-contract items map to concrete tasks or an explicitly gated later design task; no issue is closed solely by writing an ADR or plan.
- **FR-014**: Device evidence can be Deferred/Inconclusive when unavailable or unprovoked; the corresponding milestone remains open while independent work continues.
- **FR-015**: No universal AAA throughput claim is made. Before T062/T067/T069, T002 records reference hardware and the P1 queue/CPU/GPU/retirement/upload caps in p1-resource-budgets.md, with saturation/recovery tests. Full frame/thermal targets remain T085; they do not defer P1 admission limits.
- **FR-016**: Accepted architecture docs are updated with actual approval evidence and explicit lineage. Each source contract change co-lands its tests and owning docs in one contribution under contribution-policy.md; later audit tasks cannot postpone that first update. Historical decision bodies are preserved.

## Edge cases

GPU backlog/wait failure/device reset; partial startup; external registration owner loss; destructor reentrancy; foreign/stale domains; capacity/sequence exhaustion; input overflow/time regression/two contacts; no drawable surface; corrupted/truncated/wrong-platform cooked bundles; missing dependencies; cancellation during IO/decode/upload; CPU/GPU completion after World close; unknown module; missing suite; source-tree dirtiness; package/report mismatch; sparse high-water slots; deep hierarchy; long development/shipping sessions.

## Success Criteria

- **SC-001**: All P1 findings have completed regression and production acceptance evidence on PC and Android; prerequisites from R07/R08/R12 do not leave known unsafe behavior.
- **SC-002**: Baseline suites remain accounted for and passing in all applicable configurations; added suites and targeted negative cases are included in inventory.
- **SC-003**: Two project consumers load/display equivalent cooked test content on both platforms without project-specific engine edits; >128 drawables survive surface recreation without leaks/drops, with every P1 admission/memory cap respected and recorded.
- **SC-004**: Real EngineRuntime World close/session reset/failed initialization during input/asset activity produces no stale callback mutation, illegal apply or early native GPU release; tests exercise service injection, scope creation/closure and teardown, not only isolated Asset fakes.
- **SC-005**: Every listed architecture change cites an Accepted decision and applicable amendment before implementation; no gate treats Proposed as authority.
- **SC-006**: P2 closure records workload curves, allocation/memory/timing results and sustained Android behavior against approved budgets; no checkbox substitutes for absent evidence.

## Non goals

Porting Unreal machinery; mandatory GC/reflection/codegen; deferred ADR-0011 stage 3; a generic ECS before two consumers; dynamic plugin ABI; an immediate full render graph/job framework; all AAA graphics features at once. These require separate consumer-driven decisions if product scope calls for them.
