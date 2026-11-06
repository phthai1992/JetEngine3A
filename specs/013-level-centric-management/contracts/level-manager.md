# Contract: One checked Level-management surface

- Status: Implemented and verified under accepted ADR-0026 through Phase 9 (2026-11-06). [Final traceability](../evidence/traceability.md) covers all six activities, both issuers, terminal history after travel and actual production/lifecycle gates.
- Owners: GameFramework public facade; private adapter; EngineRuntime sequencing.
- Related: [spec](../spec.md), [data model](../data-model.md), [runtime](runtime-lifecycle.md).

T016 evidence: [both real v1 project proofs](../prototypes.md) demonstrate the
direct-entry versus stream/remove distinction and session-versus-World lifetime.
They justify the shared checked facade without widening its ownership or ordinary
include roots. They used lower native seats before shared manager extraction.
Phase 4 established the exact interface/permission matrix; US3/US4/US5 and
T108/T109 now complete six-activity runtime integration and final reconciliation.

## Public shape

`PlayLevelManager.h` belongs to GameFramework's ordinary public surface. Both
`PlayGame` and `PlayObject` expose exactly `GetLevelManager() const noexcept`,
returning the same small, non-owning value type. No singleton, static current
World, TLS, service locator, second World owner or public native integration root.

Implemented callable shape (abbreviated declarations):

```cpp
PlayLevelManager GetLevelManager() const noexcept; // on both gameplay bases

// On PlayLevelManager; ids are Asset::AssetId, never source paths or slot names.
PlayContentResult OpenLevel(Asset::AssetId) const;
PlayContentResult LoadStreamLevel(Asset::AssetId) const;
PlayContentResult PreloadStreamLevel(Asset::AssetId) const;
PlayContentResult UnloadStreamLevel(Asset::AssetId) const;
Core::RuntimeResult LevelStatus(Asset::AssetId, PlayLevelStatus&) const;
Core::RuntimeResult RequestStatus(PlayContentRequestId, PlayLevelStatus&) const;
Core::RuntimeResult StartupStatus(PlayStartupStatus&) const;
Core::RuntimeResult GetLevel(Asset::AssetId, PlayLevel&) const;
Core::RuntimeResult GetPersistentLevel(PlayLevel&) const;
Core::RuntimeResult SetLevelVisible(Asset::AssetId, bool) const;
Core::RuntimeResult ContentStatistics(PlayContentStatistics&) const;
Core::RuntimeResult TrimContentCache() const;
```

Unload takes an AssetId intentionally: preloaded content has no live PlayLevelRef
but must be discardable through the same operation. GetLevel returns the existing
checked Level view for object operations; this does not add another management
entry point. No generic mode/default overload or source-path lookup is introduced.
No gameplay-facing cleanup-retry authority is exposed.

Ordinary headers use only existing Core/Application/ObjectRuntime/Asset public
roots. Native EngineRuntime/World/RenderCore types stay behind the private adapter.
No new module or public dependency edge is necessary.

## Borrow and invocation lifetime

Manager values borrow the existing application arena, own nothing, and expire at
the end of the issuing outer gameplay invocation. Reacquire via the same getter
each callback; retain inert request tokens and snapshots, not command authority.
This explicit invocation-bound contract is stricter than a cacheable PlayWorld.

The manager records, privately, session generation/domain, invocation anchor and
exact epoch, permission ceiling, optional issuing World identity/generation,
optional issuing Level/object identity and candidate transaction. Copies allocate
no arena slot. Supported native use ends when the application root is destroyed.

- Session-origin access may be issued while safely worldless; it permits OpenLevel
  and status/statistics, not streaming/lookup/visibility/trim without a live World.
- Published-world access is issued against that World and the current invocation.
  It never silently follows a replacement World.
- Object-origin access additionally revalidates the issuing object's membership
  and non-Ending state, including self-removal earlier in the same callback.
- Nested visitors inherit the outer epoch and the narrowest ceiling. Calling a
  retained PlayGame reference from candidate/object code cannot elevate authority.
- Constructor/binder/closing/Stop/Release/shutdown/native-release paths issue no
  usable manager. All manager operations, including fresh status reads, reject
  during cleanup. Existing copied snapshots/cleanup diagnostics remain usable.

Arena checking must add an explicit exact-epoch rule for manager operations:
existing RequestLevel checks alone do not enforce that rule. Resolve within the
source-owned arena/session, not through thread-local/global context.

The arena/dispatcher records the active outer callback issuer explicitly, using
owner-thread scoped state restored on callback/visitor return. Both getters inherit
that origin and the narrowest ceiling; an object getter additionally validates
its own object when different. Calling the game getter after the invoking object
requests its own destruction cannot discard that object's origin. Do not infer
authority solely from which base class exposes the getter.

### Per-operation permission matrix

| Invocation | Content intents | Read/lookup | Visibility / trim |
|---|---|---|---|
| Safe worldless game OnFrame | OpenLevel only | StartupStatus, RequestStatus, ContentStatistics | Both reject; LevelStatus/GetLevel/GetPersistentLevel also reject without a World |
| Published game OnFrame / live object Update | Open/load/preload/unload, with ordinary target/role guards | All copied observations and permitted active Level views | SetLevelVisible and TrimContentCache allowed |
| Candidate setup/Prepare/Start/Ready | Open/load/preload/unload are transaction-staged; no immediate global effects | Copied observations allowed; GetLevel only for the issuing candidate, GetPersistentLevel only if that candidate is the main Level | Visibility only for that candidate, qualified to its native generation and discarded on rollback; trim rejects |
| Nested visitor | Inherit outer origin/epoch/ceiling, never elevate | Same inherited restrictions | Same inherited restrictions |
| Configure, idle/outside invocation, constructor/binder, closing/Stop/Release/shutdown/native release | Reject | No fresh manager observation/lookup authority | Reject |

Candidate visibility is a queued own-group gate, not authority over a published
peer. Its effect occurs at the existing subsequent WorldTransition; no visible
capture guarantee or partial-publication exception is added. Any getter with no
valid context yields an inert value; a captured but forbidden live context fails
the phase check. Previously copied observations and separate cleanup diagnostics
remain readable. The error precedence below still applies.

## Operation semantics

| Operation | Target and effect |
|---|---|
| OpenLevel | Included LevelDocument becomes persistent in a fresh native World; every old Level closes. Explicit reopen of current main asset is a restart. |
| LoadStreamLevel | Admit one current-World slot for an included LevelDocument and target Active. Persistent target is AlreadyAtTarget, not a second instance. |
| PreloadStreamLevel | Minimum Loaded data-only target; no downgrade of Active/pending Active; pending/committed unload rejects. |
| UnloadStreamLevel | Target Unloaded or discard preparation; persistent target rejects. Never-loaded included asset is AlreadyAtTarget without allocating a slot. |
| LevelStatus | Copied current-World actual/desired state; an included currently unadmitted asset reports Unloaded without slot admission, including after a failed/cancelled association has safely drained and been reclaimed. |
| GetLevel | Checked instance view only for allowed Activating/Active scopes; Loaded data alone has no population/view. |
| SetLevelVisible | Queue the existing native extraction gate; no member-flag/update/lifecycle or viewpoint side effect. |

Every asset argument is validated against the selected immutable package catalog
before admission: nonzero identity, included kind LevelDocument, matching schema
and budgets. Directly using an excluded source path or a WorldDocument rejects.
Only one instance of an asset per World; repeated/transformed instances are excluded.

## Receipts, history and arbitration

Reuse PlayContentResult/PlayContentRequestId and extend copied status with explicit
operation kind and target Level AssetId. Internal token fields remain domain,
origin World/open attempt, request attempt and slot/generation-qualified values.
Never use an asset alone as a live instance identity.

- Accepted queues bounded intent, not completion; apply is at WorldTransition.
- Identical pending requests coalesce and return the same token. AlreadyAtTarget
  returns no new token; OpenLevel never returns that merely because the main asset matches.
- Stream/preload of the same asset share its desired target; coalescing must retain
  the stronger Active target. Unload/cancellation acknowledges before fresh admission.
- Distinct assets advance fairly; each asset has latest accepted desired revision.
  Whole-World travel has a separate latest-open intent within the same 64-record
  session history. Pending records are never evicted to make space.
- Terminal tokens remain queryable across World travel until normal bounded
  eviction; terminal eviction returns NotFound, never a fabricated new result.
- Request records do not own plans/populations or release their charges on eviction.
- New old-World streaming requests reject during committed destination preflight;
  safe preflight failure reopens that seat. Candidate-issued intents reserve real
  tokens, but do not supersede committed intent until their transaction commits.
  Candidate rollback cancels its tokens; commit schedules them for a later boundary.
- Failure latches a revision. Explicit retry receives a fresh attempt; no frame retry loop.
- Drained terminal slot associations may be reclaimed without keeping asset
  tombstones. LevelStatus is not indefinite last-error storage: retained request
  tokens, not the current membership query, preserve Failed/Cancelled outcomes.
  No retry is generated by reclamation or history eviction.

## Validation and errors

Validate malformed/default manager, immutable owner thread, session/epoch/origin,
phase/permission ceiling, then target/catalog and capacity before reading mutable
provider state. Nested/getter calls cannot widen the enclosing invocation.

| Condition | Outcome |
|---|---|
| Default/malformed value or malformed/wrong-kind asset | InvalidArgument |
| Wrong native owner thread | ThreadViolation |
| Expired session/epoch/World/object origin | Cancelled |
| Forbidden live stage, worldless stream or persistent unload | InvalidTransition |
| Excluded asset or evicted terminal token | NotFound |
| Exhausted admitted capacity/reservation | CapacityExceeded, unchanged prior intent |
| Unsupported old content/mode | Unsupported with explicit migration/recook guidance |
| Corrupt schema/config/dependencies | DataInvalid before constructors |

Non-result outputs are usable only on success. Reject paths do not mutate the
desired target or partially write outputs. Reuse existing recoverable/fatal error
distinction: a local content failure is not proof of unsafe release, and an
accepted request is not proof of release safety.

## Migration of old callable surfaces

Keep old declarations until both projects and suites migrate in the same-source
build. Do not reinterpret OpenWorld's World AssetIds as Level AssetIds. Legacy and
PlayObjects retain eager StartupLevel/RequestLevel behavior. Old split content
methods may survive as explicitly deprecated compatibility entry points during
migration; new examples/ordinary-authoring contracts use only the manager. Remove
them from the Level-centric workflow only after callers, catalogs and both native
compiler graphs pass. Feature 012 receipts remain historical evidence, not new passes.
