# Accepted remediation implementation contracts

These accepted target requirements are not headers already implemented. ADR0012–0018 approval is recorded; remaining task-specific proof, fixture and device gates still apply.

## C1 Object authority

Games receive restricted access, never owner control. Apply scopes cannot be minted by clients. World-close access permits immediate cleanup but is store/thread/epoch-bound and expires on callback return. Transition, shutdown and rollback use the same close rule. Reject creation/registration before factory invocation while applying/closing. Object flush precedes entity release, then settled transforms. No L2 upward edge.

## C2 Identity

Every table has a nonreused domain checked before slot/generation. Instance owner binding rejects duplicate registration. Exhaustion fails closed; allocator/table/session reuse cannot revive handles. The documented atomic domain dispenser issues IDs only; it is not a global object graph/resolver. World:Object and EntityId remain unchanged.

## C3 GPU resources

CPU release forbids new recording references immediately; existing recorded/submitted uses pin native allocations. Completion derives from real fences in the correct device epoch. Discard resolves native acquire obligations. Surface teardown stops acquire and drains before physical release; failed wait/submit cannot report safe retirement. Binding metadata describes kinds/indices/counts/stages; backend knows no SceneSrt or project shader. Initial capability set is bounded by0015.

## C4 Input

Public data uses engine values, ordered sequences and monotonic microseconds. Session owns immutable batch/snapshot for the tick. Down/up within a tick yields both edges without held state. Contacts have activation identity and explicit Cancel. Overflow cancels/releases and changes epoch, followed by trustworthy baseline. Unload alone does not invent gameplay ticks. Old epochs/callbacks never reach game code. Current IInput is insufficient. Accepted ADR0019 replaces its integration gate with private native adapters on the unchanged upstream host; PC/Android production traces must be rerun.

## C5 Content

AssetId/ContentKey/ObjectId/GPU handle are distinct. Source/sidecars authored; cooked payloads generated/versioned. Decode validates schema/hash/bounds/counts before allocation. Asset owns CPU bytes/demand; host owns approved IO worker/streams; RenderCore owns residency; device owns native retirement. Workers retain no World pointer or main-thread graphics access. Completion validates request/scope/session/device generation. APK IO uses the approved source, never invented std paths, extraction loopholes or public native types. Worker enablement requires thread-safety proof.

## C6 Composition and consumers

Sandbox and ContentValidation select content/factory through authored project metadata and generated composition linked to generic Launcher. Engine/Launcher implementation names neither project. Both consume specific typed loaders before a general Asset registry/cache is extracted. Existing scene constants and textured indexed content both exercise bindings. These consumers do not automatically justify a generic ECS/job scheduler.

## C7 Numerical failure

Invalid time fails before frame mutation. Finite-negative dilation retains zero-clamp semantics. Checked view/projection returns result with unchanged output on failure. Invalid viewpoint is diagnosed/skipped; ordinary zero scale remains legal. Valid reverse-Z/non-uniform scale survives SSE/NEON tests.

## C8 Verification

Failure, omitted suite, unsupported extraction, stale artifact, no hardware and inconclusive recreation are distinct non-passing outcomes. Evidence binds revision/dirty fingerprint, configuration, toolchain and artifact hash. The requester-authorized MuMu exception and its approved P2 accommodation apply for this run; ARM64 ELF execution via libnb.so is never physical ARM64 or physical thermal/battery evidence. Visual results need observed evidence. Negative compilation must fail for the intended restriction while matching positive consumer succeeds.

## C9 P2 admission

No multi-frame render handoff without an accepted lease/publication/backpressure decision. No trace-retention change losing lifecycle evidence without an accepted observability design. World internals may optimize unchanged public semantics; mutation order, component API, persistence or threading changes need a new ADR. General scheduling waits for two implemented consumers.

## Concrete profiles and merge boundaries

C3/C5 obey [P1 budgets](../p1-resource-budgets.md) before resource/worker/service implementation. C5 includes the actual [runtime-owned Asset lifecycle](asset-session-lifecycle.md), not just local Asset requests. C7 uses [NV1](numerical-validation.md); all result-bearing contracts use [EO1](error-outcomes.md). [Contribution policy](../contribution-policy.md) requires tests and owning documentation in the same source-contract contribution.
