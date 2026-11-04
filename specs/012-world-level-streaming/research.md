# Research: Authored Worlds and Additive Levels

- Status: Phase 0 complete for the proposed design; no implementation evidence
- Owner: World/EngineRuntime, GameFramework/SceneFramework, Asset/render/tool owners
- Reviewed: 2026-11-03
- Input: [spec.md](spec.md); output: [plan.md](plan.md), [data model](data-model.md)
- Authority: Constitution 4.0.0 and accepted ADRs remain binding; [ADR-0025](../../Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md) was accepted 2026-11-03 after this research. Historical proposal wording below records design research, not source/evidence completion.

## R1 - World, Level and streaming responsibilities

**Decision**: One native World owns technical Level groups. One persistent slot
survives all additive changes; other declared slots load independently. Source
World composition and source Level populations are separate assets. V1 allows
one instance per slot, identity level placement and no cross-Level parenting.

**Rationale**: This directly supports prepared scenes and additive loading while
preserving the existing simulation and entity storage. Unreal distinguishes
ULevel's population from ULevelStreaming's request/state; its persistent/streaming
workflow is a useful reference, but its object/package machinery is unnecessary.

**Alternatives considered**: Keep a flat World file (cannot unload independent
populations); multiple simulation Worlds (wrong lifetime/isolation for additive);
World Partition (spatial automation not requested); repeated transformed instances
(identity model leaves room, but not required in v1).

Primary sources: [ULevel](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/ULevel),
[ULevelStreaming](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/ULevelStreaming),
[Level Streaming Overview](https://dev.epicgames.com/documentation/unreal-engine/level-streaming-overview-in-unreal-engine?lang=en-US),
[World Partition](https://dev.epicgames.com/documentation/unreal-engine/world-partition-in-unreal-engine).
Unreal's LoadedNotVisible is not adopted verbatim: JetEngine Loaded means an
immutable prepared plan without constructed gameplay objects.

## R2 - Source syntax and parser dependency

**Decision**: TOML 1.0.0, UTF-8, for .jetworld/.jetlevel and their .meta sidecars.
Pin toml++ v3.4.0 (MIT, C++17), disable unreleased language features, and keep its
types/includes private to the Framework host tool. Runtime never parses TOML.
Canonical saves preserve identities and semantic order, not comments/formatting.

**Rationale**: Supports comments, vectors and arrays of object tables without a
custom grammar. A versioned baseline avoids accidentally admitting newer syntax.
toml++ offers exception-free parsing without requiring changes to game callback
exception handling. Its upstream notices must accompany any later vendoring.

**Alternatives considered**: JSON (more authoring punctuation/comments absent);
YAML (more syntax/indentation complexity); custom scene grammar (own parser/tool
cost); TOML 1.1 (unnecessary for this schema, not claimed supported by the pin).

Primary sources: [TOML 1.0](https://toml.io/en/v1.0.0),
[toml++ v3.4.0](https://marzer.github.io/tomlplusplus/v3.4.0/index.html),
[pinned MIT license](https://raw.githubusercontent.com/marzer/tomlplusplus/v3.4.0/LICENSE),
[feature configuration](https://raw.githubusercontent.com/marzer/tomlplusplus/v3.4.0/include/toml++/impl/preprocessor.hpp).

## R3 - Startup and packaging selection

**Decision**: A narrow Config/DefaultEngine.ini [Worlds] schema selects
GameDefaultWorld. EditorStartupWorld is an optional editor preference only.
Generation resolves source paths to immutable boot AssetIds. Project.psd1 keeps
factory/build metadata and optional AdditionalWorldRoots for packaging; it does
not duplicate startup selection. The default World is always a package root.

**Rationale**: The user explicitly requested config like Unreal rather than editing
PowerShell metadata. Source config is authoritative; generated composition is
disposable. Loading additional declared levels cannot depend on a directory scan.

**Alternatives considered**: StartupLevel overrides (placement/game-code coupling);
magic Default filename or list index zero (implicit selection); arbitrary runtime
source paths (bypasses packaged identity and validation).

Primary source: [Unreal configuration](https://dev.epicgames.com/documentation/unreal-engine/configuration-files-in-unreal-engine).
Local evidence: [composition generator](../../Scripts/Build/GenerateProjectComposition.ps1)
currently emits exactly files 0..2 and one shader; [cook script](../../Scripts/Build/CookProjectContent.ps1)
checks exactly three assets. Both need deliberate counted-catalog migration.
The technical cooker also writes fixed Project/mesh|texture|material.jec and one
project manifest. A counted runtime catalog alone is insufficient: use explicit
LevelStreamingCookSources and generic --asset-set output namespaces while keeping
legacy one-source bytes/keys. This makes distinct-content stress producible.

## R4 - Ownership and callback placement

**Decision**: L5 owns LevelId/entity membership and publication/visibility eligibility.
L6 GameFramework owns PlayLevel, managed membership and selective dispatch. L6
SceneFramework owns schemas/codecs/plans. L4 owns generic request sequencing and
Asset scopes. The optional content provider interface is owned by GameFramework's
Host contract and implemented in SceneFramework, injected through public factories.

**Rationale**: Existing GameFramework's private adapter must not be included from
SceneFramework. A public lower-owned provider seam preserves compile direction
and one ObjectTable. No Engine -> Framework dependency or new Core service.

**Alternatives considered**: Put PlayObjects in native World (upward semantics);
SceneFramework include GameFramework Private (unsupported coupling); ambient
current-level/global provider or TLS construction authority (hidden ownership).

Local evidence: [runtime layers](../../Docs/Architecture/09-runtime-layers.md),
[SceneFramework boundary](../../Framework/Source/SceneFramework/README.md),
[host application surface](../../Framework/Source/GameFramework/Public/Host/PlayApplication.h),
[adapter](../../Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp).

## R5 - Deferred startup and atomic Level publication

**Decision**: Only the new LevelStreaming composition opts into deferred startup.
Prepare all required initial plans first. Create the candidate World, construct
initial populations in persistent/declaration/object order, Prepare, call native
BeginPlay once, Start, settle and publish the whole initial World. Later additive
activation does not reenter World BeginPlay or whole-World ready/closing callbacks.

**Rationale**: Current Initialize synchronously opens/starts a World. Current
Prepare/Start(world,false) tolerates individual object failures and exposes Ready
records individually; it cannot be used unchanged for atomic Level activation.
Add a Level publication predicate to lookup/tick/extraction; candidate references
remain Pending/no borrow until commit. Preserve callback-created later cohorts.

**Alternatives considered**: Initialize success falsely means content ready;
publish each object as it starts; create a hidden extra boot World; restart native
World lifecycle on every additive activation. All violate the intended contract.

Local evidence: [WorldContext.cpp](../../Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp)
open/published sequence, [EngineRuntime.cpp](../../Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp)
Initialize/WorldTransition/Asset apply, [PlayDispatcher.cpp](../../Framework/Source/GameFramework/Private/PlayDispatcher.cpp)
Prepare/Start, [lookup](../../Framework/Source/GameFramework/Private/PlayWorldState.cpp).

## R6 - Requests, selective unload and errors

**Decision**: One desired target and one executing attempt per slot, generation-
qualified tokens, bounded terminal history. Same-target repeats coalesce;
independent slots never overwrite one another. Receipt queues a command; logical
unload commits at WorldTransition after callbacks unwind. Only then expire normal
Level access. Stop/Release are selective; native disposal completes at DeferredRelease.

**Rationale**: WorldContext's one last-request-wins descriptor is for whole-World
travel, not independent levels. Current BeginClose/Unbind and FailStep affect the
whole World; using them for a level would close survivors. Safe local errors go to
operation status; uncertified cleanup retains owners and blocks unsafe session
progress, rather than falsely promising error isolation in an unsafe condition.

**Alternatives considered**: Immediate graph mutation inside an update/visitor;
immediate native Level disposal through whole-World close access; release budgets
as soon as unload is requested; unlimited completed-request/tombstone history.

Local evidence: [WorldContext.h](../../Engine/Source/Runtime/EngineRuntime/Private/WorldContext.h),
[dispatcher Close/Drain](../../Framework/Source/GameFramework/Private/PlayDispatcher.cpp),
[FailStep](../../Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp),
[admission](../../Framework/Source/GameFramework/Private/PlayAdmission.cpp).

## R7 - Explicit configuration codecs

**Decision**: A stable persistence key + data version maps to existing ClassInfo
and explicit validate/decode/typed-construction functions. The prepared plan owns
decoded values; constructor arguments initialize data before OnPrepare. No field
reflection, new RTTI identity, dynamic plugin loading or ClassInfo layout change.

**Rationale**: Existing Create<T>(spawn,args...) supports constructor-only types;
Find borrows only Ready records. A Pending-object setter phase would bypass the
checked model. Tools validate common structure; a project-linked content checker
uses real codec registrations without constructing objects. Explicit source
dependency lists must cover every asset returned by a codec's dependency check.

**Alternatives considered**: Extend ClassInfo with property offsets, deserialize
memory, or compile scene placement into C++. All add unnecessary machinery.

Local evidence: [ClassInfo.h](../../Engine/Source/Runtime/ObjectRuntime/Public/ClassInfo.h),
[PlayWorld.h](../../Framework/Source/GameFramework/Public/PlayWorld.h).

## R8 - Cooked format and bounded catalog

**Decision**: Preserve JETCOOK1/kinds 1..3. Add JETCOOK2 World/Level kinds 4/5,
generic envelope integrity at Asset and domain validation at SceneFramework.
Use the deterministic scalar value body in [cooked-content.md](contracts/cooked-content.md),
not native/SIMD dumps. Catalog hard cap remains 64 records, shader cap two.

**Rationale**: Current validator rejects kind >3; fixed three-file content and
loaders assume mesh/texture/material order. An explicit version/compatibility
bridge is required. World/Level definition files count toward the same catalog.

**Alternatives considered**: Pretend new bytes are schema 1, grow arrays silently,
let Asset decode PlayObject semantics, or ship source TOML in Runtime.

Local evidence: [CookedPayload.cpp](../../Engine/Source/Runtime/Asset/Private/CookedPayload.cpp),
[ProjectContent.h](../../Engine/Source/Runtime/Asset/Public/ProjectContent.h),
[ProjectContent.cpp](../../Engine/Source/Runtime/Asset/Private/ProjectContent.cpp).

## R9 - Shared residency and real retirement

**Decision**: Level-scoped CPU demands use existing Asset coalescing. Replace
World-lifetime append-only visual/cache use with bounded entry claims and
generation-qualified packet/submission pins, preserving real GPU fences. Deduplicate
technical mesh/material/texture data separately from mesh/material draw tuples.

**Rationale**: Asset already coalesces catalog requests across scopes and evicts
unreferenced Ready nodes. GPU store currently substitutes its private scope for
the caller, drops entries only on whole-store Close, and fills 64 entries over its
lifetime. Framework tuple tracking and renderer observations also append by World.
Visual-status validation accepts only current World scope. All must change.

Current packets use std::shared_ptr<GpuContentStore> as a coarse lifetime pin.
That source fact is not authority to introduce more reference counting under the
binding no-RC policy. The proposed contracts use an explicitly owned service and
bounded value claim/pin tokens, and migrate coarse pin surfaces in the same
coordinated rebuild while preserving legacy behavior and fence safety.

**Alternatives considered**: Close a global cache when one level unloads (breaks
survivors); keep every visited tuple forever (eventual exhaustion); per-PlayObject
demands/refcount pointers (fan-out/ownership violation); free on CPU unload or
WaitIdle for every removal (unsafe or unnecessary stalls).

Local evidence: [AssetSessionService.cpp](../../Engine/Source/Runtime/Asset/Private/AssetSessionService.cpp),
[GpuContentStore.cpp](../../Engine/Source/Runtime/RenderCore/Private/GpuContentStore.cpp),
[PlayVisuals.cpp](../../Framework/Source/GameFramework/Private/PlayVisuals.cpp),
[SceneRenderer.cpp](../../Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp),
[FramePacketPool.h](../../Engine/Source/Runtime/EngineRuntime/Private/FramePacketPool.h).

## R10 - Admission and memory accounting

**Decision**: 16 declared slots including persistent; at most four retained
preparation/plan owners including activation-held plans and cancelling work until
actual release; 64 operation records including active,
cancel-awaiting and terminal history; one activation batch per WorldTransition.
At most four slots including persistent start active, so required initial plans
can all validate before any constructor without exceeding the four-plan cap.
Reserve 4 MiB total plan/config/boot scratch from the existing asset/preparation
CPU allowance, not above it. Keep global PlayLimits and service hard capacities.

**Rationale**: Up to 16 Level scopes plus existing session/World/residency scopes
fit 32; reservations still reject early if other accepted work consumes capacity.
The existing application arena has 64 slots. No cap is multiplied by level count.
Cancel/retire acknowledgement, not logical removal, releases reservations.

The PC/Android asset CPU profiles are 256/96 MiB; GPU 256/128 MiB; retiring is a
64/32 MiB subset; IO 8/4 MiB; uploads/frame 8/4 MiB. Launcher already reserves IO
and renderer space, leaving Asset 160/60 MiB minus byte-source metadata. The new
4 MiB source-owned plan pool is reserved from that remaining allowance, leaving
Asset 156/56 MiB minus metadata. Captured Asset work stays charged to Asset.
Native object/Framework metadata budgets and other process memory are separate.

**Alternatives considered**: Per-Level copies of 2048-object/asset limits;
uncounted preparation buffers; claiming a 2048-object batch is hitch-free. Rejected.

Local evidence: [P1 resource profile](../010-architecture-remediation/p1-resource-budgets.md),
[Launcher reservation](../../Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp),
[PlayTypes.h](../../Framework/Source/GameFramework/Public/PlayTypes.h),
[Asset limits](../../Engine/Source/Runtime/Asset/Public/AssetSessionService.h).

## Resolved research and authority

All design questions have a chosen outcome in R1..R10 and the contracts; there
are no remaining user clarification requests. Threshold performance tuning is an
implementation measurement, not an unresolved ownership decision. Tests must
exercise more than 64 historical tuple combinations using a bounded catalog;
100 repetitions of identical content alone cannot prove eviction.

Proposed ADR-0025 narrowly changes ADR-0007 synchronous opening, ADR-0024 D2..D8
where Level scope/publication/resource lifetime is added, and ADR-0016 new
formats/catalog/demand lifetime. It preserves owner control, no-RC/no-GC, identity,
two-consumer sequencing and ADR-0015/0021/0022/0023 obligations. Source/document
drift is recorded here, not fixed by rewriting accepted history during planning.

Research was performed by the plan workflow's two read-only research agents and
consolidated against native source and the primary sources above. No source or
device test was executed as research acceptance.
