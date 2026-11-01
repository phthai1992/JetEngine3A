# Error outcome profile EO1

Status: implemented shared vocabulary under accepted ADR0015/0016 and the follow-up resolution of analysis U1. RuntimeResultCode appends values9–14 while retaining values0–8. Native execution, retirement and asynchronous residency remain separate implementation tasks.

## Shared result vocabulary

At T066, append generic `Unsupported`, `Cancelled`, `NotFound`, `IoFailure`, `DataInvalid` and `CapacityExceeded` values to `Core::RuntimeResultCode`, preserving existing values/order. These codes describe generic outcomes, not GPU/asset/platform policy; Core acquires no higher-module dependency. Existing InvalidArgument, InvalidTransition, GraphicsFailure and ThreadViolation remain available. Stage identifies the owning operation; message is human-readable and never parsed for control flow.

| Condition | Code | Required behavior |
|---|---|---|
| Valid request for unimplemented format/binding/capability | Unsupported | No fake support or partial resource |
| Accepted request cancelled or result invalidated by its scope | Cancelled | No gameplay callback into closed scope; release only after outstanding uses end |
| Requested manifest-approved content absent | NotFound | Optional asset can select declared placeholder; mandatory startup rejects open |
| Stream open/read failure or short read | IoFailure | Preserve IO detail privately; no native error type in public result |
| Bad encoded version/kind/hash/bounds/indices | DataInvalid | Reject before publication; do not reinterpret unknown schema |
| Queue/pool/admission limit exhausted | CapacityExceeded | Reject admission without partial state; explicit retry/cancel |
| Invalid caller scalar/descriptor or unsafe numeric construction | InvalidArgument | Preserve caller output/state |
| Illegal phase/lease/state | InvalidTransition | Reject without applying work |
| Wrong owner thread | ThreadViolation | Reject in configurations required by owning authority contract |
| Native graphics execution/ambiguous submit failure | GraphicsFailure | Owning device transitions to failure/teardown policy |

Unsupported/Cancelled/CapacityExceeded and optional content failures are Recoverable. Mandatory startup failure can preserve the same code with Fatal severity; that decision belongs to the operation owner and is explicitly tested. A cancellation is never reported as Success merely because cleanup succeeded.

Pending is a request/ticket state, not a successful completed result or a new error code. Asset terminal status carries a result; RHI tickets distinguish Pending/Completed/Failed/Cancelled and carry a device epoch. The backend owns device-loss state and native teardown handling; no consumer guesses it from message text. Native error numbers or pointers remain private.

## Tasks and tests

T066 updates `Core/Public/RuntimeResult.h`, public RHI contracts, compiler consumers and backend Unsupported stubs together, plus the Core contract README. T061 may declare Asset interfaces using existing codes; T069's general request service and T071's final cooker/package path must use EO1 after T066. Minimal early typed fixtures report validation failure through existing InvalidArgument until the atomic mapping migration; they do not claim the final request/error contract is complete.

Owning tests exercise each code/severity and no-side-effect guarantee on PC and native ARM64. T077 covers absent/corrupt content and cancellation at every state. T081 audits the already co-landed error docs. Structured validation results use codes/states, not localized log matching.
