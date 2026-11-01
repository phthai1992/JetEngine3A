# Remediation data model and ownership

Status: accepted target contracts; source migration remains pending. Native struct bytes are not a persistence format.

| Concept | Identity and fields | Owner/lifetime | Invariant |
|---|---|---|---|
| ObjectId | domain64, index32, generation32 | Immutable issuing-table domain; runtime only | Foreign/stale IDs rejected; no wrap/reuse; not AssetId |
| Object client | Restricted store-bound view | Session store; caller borrow | Cannot recover apply/control |
| Apply/close access | Store, thread, active epoch, permitted operation | Sequencer scope; callback expiry | Copies do not extend authority |
| Registration | Instance and owning store/domain | External owner unregisters before instance destruction | At most one live binding |
| Input batch | Epoch/session/sequence/monotonic time, up to256 events | Private translation; immutable session commitment | No stale effect; overflow interrupts history |
| Contact | Epoch-local activation serial, phase/position/delta | Down to Up/Cancel; up to10 | Separate mouse/contact channels, initial delta zero |
| GPU handle | Typed index/generation plus device epoch | Device native owner | CPU invalidation separate from native retirement |
| Frame/submission lease | Epoch/surface/serial/usage refs | Recording then submission | Acquire/submit/discard resolves once |
| AssetId | Authored128-bit UUID | Source identity, stable across rename | Duplicates fail |
| ContentKey | SHA256 relevant inputs/settings/dependencies/platform/tool version | Disposable derived data | Deterministic canonical inputs |
| Cooked payload | Version/kind/key/lengths/bounded offsets; manifest carries separate full-payload SHA256 | Generated bundle; service owns bytes | Validate bounds before allocation and payload integrity before publish; explicit little endian |
| Demand/request | Asset/request/scope/session generations, cancellation | Content/session scope; worker IO | No World pointer on worker; late results suppressed |
| GPU residency | Asset/key/device epoch/upload ticket/state | RenderCore/device-facing owner | Ready CPU is not Resident GPU; frame use pins |
| Module entry | Owner roots/edges/sources/platforms/capabilities | Authored shared metadata | Overlays cannot invent private edges |
| Evidence | Schema/revision/dirty/catalog/artifact/device/status/duration | Generated per run | Required omission/defer never passes |

## State transitions

Store: `Running -> Applying -> Running`; temporary World close uses `Running -> ClosingWorld -> Running`, after which the replacement World can populate normally. Final session/store teardown uses `Running -> ShuttingDown -> Terminated`. Reject creation/registration during apply, each close callback and shutdown, while owner control can drain existing-object requests. Close access expires before World memory release; temporary close never permanently disables a surviving session store.

Input: `Baseline -> Active -> Interrupted -> Baseline`. Overflow/time discontinuity changes epoch. Render skipping alone does not stop simulation input. Shutdown drains subscriptions before callback storage destruction.

Asset CPU: `Queued -> Reading -> Validating -> Ready`, terminal `Failed/Cancelled`. Cancel can detach one demand from shared ready bytes. GPU: `Absent -> Uploading -> Resident -> Retiring -> Absent`; failed/stale work retires without becoming Resident.

Evidence: `Pending -> Running -> Passed/Failed/Deferred/Inconclusive/NotApplicable`. Only Passed satisfies an applicable required leg; NotApplicable requires its declared rule. Device tasks remain unchecked for Deferred/Inconclusive.

## Compatibility

SIMD values encode as explicit scalar fields for content. ClassRegistry names remain runtime construction labels; persistent gameplay TypeId/property schemas need a separate consumer and decision.0013 does not implement World:Object or widen EntityId. Audit World generation overflow in US6; GPU retirement follows0015. ID equality/hashing/diagnostics migrate with every field addition.

## Detailed implementation profiles

[Asset/session lifecycle](contracts/asset-session-lifecycle.md) defines runtime injection, World-scope ownership and teardown. [NV1](contracts/numerical-validation.md) fixes the numerical oracle. [EO1](contracts/error-outcomes.md) fixes generic error outcomes. [P1 budgets](p1-resource-budgets.md) define admission and memory caps before worker/residency work.
