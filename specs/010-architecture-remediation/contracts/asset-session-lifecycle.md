# Asset service and World demand lifecycle

Status: integration contract under accepted ADR0016, resolving analysis G2. No service or callback implementation is added here.

## Composition and creation

The composition root creates the approved host byte source before the runtime session and injects an Asset public interface into EngineRuntime; Runtime never includes Programs. EngineRuntime owns one session Asset service and its demand-scope registry, initialized before `IGameInstance::OnInit`. OnInit receives restricted asset request/read access through the session contract, not the IO worker, native streams or service teardown authority. Establish this integration at T069 in EngineRuntime public/private APIs and project bootstrap, not merely in isolated Asset tests.

## World and request scopes

WorldContext asks the runtime-owned scope controller to create a generation-checked demand scope before `OnWorldOpening`. Its descriptor is passed with the game callback context and contains no World pointer for workers. On failed open, transition close or shutdown, mark that scope Closing before invoking closing callbacks: new requests fail, pending delivery is suppressed, and already-owned objects can release demands through normal closing cleanup.

Closing callbacks and object cleanup run before World memory is freed. Cancel that scope's requests and detach its ready-payload demands; a completed read may release bytes without gameplay delivery. The World can be released once workers/completion records retain no borrow of its memory. Submission-pinned GPU allocations retire independently after fences, so World close never forces an unsafe early GPU free. Replacement World obtains a new scope generation; same AssetId does not revive the old request.

## Completion and shutdown

Pump completion on the runtime owner thread in the Tick-phase prologue, after WorldTransition and before World.Tick/Game.OnTick; validate session, scope and request generations before publication. A completion arriving during transition can publish only to an open surviving scope. Do not invoke game callbacks from the host worker.

Session shutdown/failed initialization stops admission, closes scopes, runs legitimate object/game closing cleanup, cancels and awaits that session's reads, drains or discards completions, then destroys game/service state. Preserve buffers until worker acknowledgement. The host source outlives the session and can serve a replacement session with a new generation. Final host teardown joins its read worker only after all session users are quiescent. Device loss invalidates GPU residency epochs; CPU identities/payloads obey their own service lifetime.

## Implementation and validation

T069 includes the service owner/injection/access, scope creation/invalidation and ordered completion pump in `EngineRuntime/{Public,Private}`, `WorldContext`, `IGameInstance` and project composition. It is a separate integration slice from T075 render extraction and does not alter World storage. Tests at T077 use real EngineRuntime transitions, failed OnInit/open, last-World shutdown, replacement session and delayed IO/upload completion, in addition to local Asset fakes. T079/T080 execute both projects on PC/native ARM64 and bind results to budget profile and artifact hashes.
