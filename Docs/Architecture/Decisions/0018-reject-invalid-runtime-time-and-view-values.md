# 0018: Reject invalid time and view construction explicitly

- Status: Accepted
- Date: 2026-10-31
- Decision owners: Repository owner; EngineRuntime, RenderCore, World and game consumer owners
- Scope: Public time-dilation result, scaled-time validation and view/projection construction failure semantics
- Supersedes: Narrowly supersedes ADR-0009 view helpers returning an identity fallback for rejected projection inputs; all module edges and ADR-0010 reverse-Z rules remain unchanged
- Superseded by: None

## Acceptance record

- Accepted: 2026-10-31 by the repository owner / task requester for every listed affected-owner scope.
- Evidence: `Tôi chấp nhận ADR 0012–0018 và đề xuất sửa Constitution II.`
- Confirmation: the requester subsequently authorized correction of all seven analysis findings and synchronization of the decisions/Constitution, while explicitly excluding production implementation.
- Implementation status: not implemented by this documentation change. Historical conditional/proposal wording below describes the reviewed design; the Accepted status governs authority. Native builds, capability proofs and device acceptance remain required tasks.
- Implementation clarification approved by the follow-up request: [Numerical validation NV1](../../../specs/010-architecture-remediation/contracts/numerical-validation.md) supplies deterministic acceptance oracles without replacing the math gateway or historical decision text.

## Context

Review R12 reproduced a successful Tick after NaN time dilation that contaminated World time. A singular viewpoint transform produced non-finite view elements. Existing projection helpers return identity on some invalid inputs, making invalid construction indistinguishable from a legitimate value. Fixing finite checks internally is compatible; replacing public failure semantics needs an explicit decision.

## Decision drivers

- Invalid data must not corrupt state on PC or Android.
- Valid non-uniform scale and accepted math conventions must remain supported.
- Callers must distinguish rejected construction from identity transforms.
- Runtime time policy stays in EngineRuntime; render math stays in RenderCore.

## Considered options

1. Add checks while keeping silent setters and identity fallbacks indefinitely.
2. Return explicit results, preserving previous state/output on failure.
3. Assert only in Debug or globally forbid zero-scale entities.

## Decision

Choose option 2. `EngineRuntime::SetTimeDilation` returns an engine result. Non-finite dilation fails without mutation; finite negative values retain the existing clamp-to-zero behavior. Tick validates raw delta and the effective scaled delta before committing input, executing transitions or changing time/counters. Overflow fails without partial frame mutation. Pause produces zero scaled delta but does not authorize invalid raw delta.

RenderCore exposes result-returning `TryMakeViewFromWorld` and `TryMakePerspective` with output parameters left unchanged on failure. Public signatures use existing Core result/math types and introduce no new module edge. The old ambiguous construction helpers are removed after all in-repository consumers migrate in the same independently buildable change.

A perspective requires finite values, `0 < verticalFov < pi`, positive aspect, and `0 < near < far`. View construction requires finite input, a numerically usable inverse, and finite output. The implementation must use a scale-aware invertibility test or checked inverse, not assume one absolute determinant epsilon works for every coordinate scale. Zero scale remains legal on ordinary entities; only a viewpoint requiring inversion is rejected.

EngineRuntime handles an invalid viewpoint as a skipped view with an observable rejection counter/diagnostic. It renders a valid clear-only frame rather than forwarding a non-finite matrix, failing the session or mutating the entity. A future multi-view renderer can skip each invalid view independently.

## Ownership and lifetime

Results and matrices are caller-owned values. Helpers retain no inputs, allocate no persistent state and remain usable in headless tests. EngineRuntime owns time policy and emits failure evidence; RenderCore performs math-domain validation without gameplay knowledge.

## Rationale

Explicit failure localizes configuration/content errors and is easier for an agent to use correctly. A global ban on zero scale would change unrelated World semantics. The accepted math gateway and reverse-Z convention require no replacement types or constitution amendment.

## Consequences

### Positive

- Invalid state is rejected before mutation.
- View failure is distinguishable from a legitimate identity matrix.
- Both instruction sets exercise the same mathematical contract.

### Negative

- Setter/helper signatures and error handling change for callers.
- Numerical thresholds require tests at different coordinate scales.
- View rejection needs bounded observability even without full tracing.

### Follow-up work

- [ ] Accept before changing public signatures/fallback behavior.
- [ ] Add regression cases for NaN, Infinity, overflow and singular viewpoints before implementation.
- [ ] Migrate runtime, renderer tests and project consumers; update public contracts and quickstarts.

## Validation

MSVC and native NDK compilation must pass. Run the same named cases on x64 and native ARM64: finite boundaries, negative clamp, paused frames, multiplication overflow, singular/near-singular viewpoints, valid non-uniform scale, invalid near/FOV and output-unchanged failures. Confirm World time, input commitment and counters are unchanged after rejected time. Valid reverse-Z near/far expectations remain identical. Device rendering skips invalid views without invalid GPU input.

## Migration and removal

Land compatible private finite-input protection first where possible. After acceptance, migrate all consumers before removing identity-fallback helpers. Do not add a compatibility helper that silently converts failure to identity. Rollback must preserve finite-state protection and migrate consumers atomically; restoring an unsafe behavior is not a valid recovery strategy.

## Revisit conditions

Infinite-far projections, reversed/infinite timestep semantics, large-world coordinate types or additional view models require an extension of the accepted input domain.

## References

- [Review R12](../Reviews/2026-10-31-aaa-architecture-review.md)
- [ADR-0009](0009-render-scene-boundary.md)
- [ADR-0010](0010-depth-buffer-reverse-z.md)
- [Remediation plan](../../../specs/010-architecture-remediation/plan.md)
