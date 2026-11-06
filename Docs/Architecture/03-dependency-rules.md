# Dependency Rules

## Status

- Maturity: required rules
- Scope: all source modules
- Last reviewed: 2026-08-16

## Allowed direction

### Implemented Feature013 boundaries (ADR-0026)

[ADR-0026](Decisions/0026-level-centric-management.md), accepted 2026-11-05 for all
affected scopes, changes root/admission/facade policy, not compile directions.
GameFramework's ordinary PlayLevelManager uses only existing public Core/Application/
ObjectRuntime/Asset roots. Native routing stays in its private adapter through
EngineRuntime/World public contracts; no Private include, global/TLS resolver or
Engine-to-Framework edge is allowed. Both getters inherit the active outer issuer,
exact epoch and narrowest permission ceiling; a retained game reference cannot
elevate candidate/object authority or follow a replacement World.

L4 owns generic graphics-free tagged root/open/preparation values and callback
sequencing; L6 implements them through the public Host seam, including exact
factory/ContentSessionLease forwarding of arguments and cleanup releaseReady.
Independent project proof targets consume public v1 codecs/real registrations and
fixed bounded entries without required World wrappers or shipping test linkage.
Both observed proofs must precede new shared semantic provider/tool extraction.

L3 validates generic Level dependency edges without parsing main-screen settings;
L5 remains technical membership/extraction. Host parsers/migration and generated
boot dispatch stay in their existing owners. Eager and explicit legacy World-root
callers retain their defaults/field meanings until migration. Existing identity,
Foundation/math, no-RC, packet/fence and native apply boundaries are unchanged.

[Final Feature013 traceability](../../specs/013-level-centric-management/evidence/traceability.md)
records both actual compiler/include graphs, the complete profile matrix and paired
boundary fixtures under these unchanged directions.
See [Feature013 tasks](../../specs/013-level-centric-management/tasks.md) for source
and native verification gates; acceptance alone is not evidence of implementation.

### Accepted Feature012 edges (ADR-0025)

Accepted on 2026-11-03; source migration is tracked in
[Feature012](../../specs/012-world-level-streaming/tasks.md). SceneFramework
consumes public GameFramework/Asset/Core contracts. Its content factory/provider
implements GameFramework's public Host interface; it cannot include that module's
Private adapter. The optional factory is transferred to the application source,
and a fresh uniquely owned provider belongs to each session adapter. Runtime
callbacks use lower-owned values/borrows, never Framework types.

Framework WorldLevelTool may depend on public SceneFramework/Asset/Core contracts
and privately use the pinned host-only toml++ capability. Only Windows host-tool
targets receive that include root/feature configuration. Runtime, Android native
targets, ordinary gameplay/public headers and Engine AssetCooker receive none.
Source parsing/writes remain host operations; no Runtime-to-Programs edge or
Engine-to-Framework edge is introduced. Project-owned prototype host targets may
use this capability before shared extraction; shipping project libraries may not.

L5 owns technical Level handles, but L3 packets/feedback retain only copied render
values and lower-owned claim/pin tokens, never native Level/World/provider handles.
Asset validates generic envelopes/catalog DEPS; SceneFramework validates gameplay
bodies/codecs. Renderer never traverses simulation. Default-compatible root/catalog
adapters preserve eager profiles during same-source migration. The no-RC/no-GC,
private apply authority and exact Foundation/math boundaries remain binding.

```text
Project
  -> Framework
      -> World  (the simulation container)
          -> RenderCore / Asset / Application and other public engine-service contracts
              -> GraphicsRHI / Platform / Core

ForgeBackend -> GraphicsRHI / Core and private The Forge headers
Launcher    -> EngineRuntime / ForgeBackend / Asset and private host headers
```

The sequencer and the hosts sit beside that chain:

```text
EngineRuntime -> World                the one sanctioned upward compile edge
EngineRuntime -> Renderer / RenderCore / Asset / Application / GraphicsRHI / Core
Renderer      -> RenderCore / GraphicsRHI / Core
Project and Framework -> the EngineRuntime public session contract (IGameInstance)
GameFramework ordinary headers -> Core / Application / ObjectRuntime / Asset
GameFramework private adapter -> public World / RenderCore / EngineRuntime
GameFramework Host header -> EngineRuntime's graphics-free source contract
Launcher      -> EngineRuntime; The Forge only inside Private/FoundationHost
```

This is a simplified ordering. A module may skip layers and use an approved
lower-level public contract, but compile-time dependencies may never point
upward — with exactly one sanctioned exception: `EngineRuntime` owns the world
slot and therefore depends on `World`. That owner edge is recorded in
[09-runtime-layers.md](09-runtime-layers.md); the reverse edge is forbidden.

Call direction is not dependency direction. The Forge drives the outermost loop
and calls up into `EngineRuntime` through the launcher's private `IApp` host;
`EngineRuntime` calls up into the game through `IGameInstance`. In both places
the compile edge points down and only the call points up.

`World` sits above the engine services and **calls down into them**: it pushes
drawable entities into a `RenderCore` builder the same way Unreal's
`UPrimitiveComponent` pushes into `FScene`. `RenderCore` and `Renderer` must
never depend on `World`. `EngineRuntime` sits beside this edge: it owns *when*
the push happens and owns the buffer it lands in, not the push itself. See
[09-runtime-layers.md](09-runtime-layers.md) for the layer model and the
placement procedure.

### Implemented PlayObject integration (ADR-0024)

[ADR-0024](Decisions/0024-playobject-and-playworld-gameplay-layer.md) authorizes
the Framework edges above, including a private Framework IGameInstance adapter.
Only that adapter translates gameplay operations to native World/session
contracts. Native ObjectRuntime hooks stay generic and Core-only; no Engine
module includes or links Framework. Renderer/RenderCore observations use their
own lower-layer value contract, never EngineRuntime's game-status header.

Launcher bootstrap singly owns an Engine-owned IGameInstanceSource; Runtime
borrows it across a session, and the Framework source owns a fixed application
arena across resets. Copied views borrow that arena, never use reference
counting, retain a provider or recover registry control. Their supported use
ends at application-root destruction. Closed bindings clear provider/World/input
pointers before slot generation advancement. All public gameplay operations
check thread/scope/stage in every build. A cleanup view cannot widen a saved
normal view's rights. Unsafe checked cleanup prohibits native apply/DestroyAll
as well as tick/extraction/replacement.

These rules are implemented in the shared source/catalog on Windows and Android.
[Feature011 tasks](../../specs/011-playobject-lifecycle/tasks.md) separate native,
production, capture and resource evidence.

## Hard rules

1. Direct foundation includes are allowed only at three canonical boundaries:
   `ForgeBackend/Private/**` for graphics translation,
   `Programs/Launcher/Private/FoundationHost/**` for private
   IApp/application-entry adaptation plus the exact read-only cooked-byte role
   in Constitution4.0.0 through public `IFileSystem.h`, and the exact file
   `Engine/Source/Runtime/Core/Public/Math.h`, which may include only
   `Common_3/Utilities/Math/MathTypes.h`.
2. The exact Core gateway exposes only `JetEngine::Math::Vec2`, `Vec3`, `Vec4`,
   `Quaternion`, `Mat3`, `Mat4`, `MatrixTransform`, and `Transform`. Public
   consumers must include `Math.h` and use those aliases; they may not expose raw
   or non-allowlisted upstream spellings even when transitively declared.
   Graphics, renderer, resource, command, swapchain, window, Android-native,
   application-host, and lifecycle types remain forbidden from general public
   contracts.
3. `Core` may not depend on another JetEngine runtime module. Its sole Forge
   dependency is the pinned header-only math capability through the exact
   gateway; it must not add wrapper storage, conversions, graphics, host,
   platform, Framework, or Project dependencies.
4. Engine modules may not depend on Framework.
5. Engine and Framework modules may not depend on a game project.
6. A game project may only consume public module headers.
7. Renderer consumes render-scene data; it does not traverse gameplay objects.
8. Framework components refer to graphics and assets through stable handles, not native pointers.
9. Programs may depend on Runtime; Runtime may not depend on Programs.
10. Tests may depend on the module under test and explicit test utilities, but production modules may not depend on tests.
11. `Tests/Architecture/verify-foundation-boundary.ps1` and the public-contract
    compile target are build gates; exactly one production entry must reside in
    `Launcher/Private/FoundationHost`.
12. `ANativeWindow`, `ANativeActivity`, `android_app`, and other Android native
    types follow the same rule as The Forge types: they may appear only inside
    approved private platform adaptation and must not enter a public contract.
13. The public ForgeBackend surface adapter uses engine-owned types
    (`IGraphicsDevice`, `RuntimeResult`, and an integer-sized borrowed value).
    Native conversion and lifetime state remain private to ForgeBackend.
14. JetEngine must not own an Android Java/Kotlin Activity or place game/runtime
    ownership in Java/JNI. Generated packaging copies the pinned upstream
    `ForgeBaseActivity` unchanged and launches the existing native `JetEngineApp`.
15. Android build metadata and tooling are opt-in under
    `Scripts/Build/Android/**`. Windows generation and build code must not import
    that manifest, probe Android/JDK/NDK/Gradle tools, or require their variables.
16. `World` may depend on the `RenderCore` public contract, downward, to push
    render data into a builder. The reverse is forbidden: `RenderCore` and
    `Renderer` must declare no include or reference edge to `World`, to a
    Framework module, or to a project, and the build manifests must make that
    checkable. `World` still owns no view semantics — which entity the player
    sees through is a gameplay rule and stays above it.
18. `ObjectRuntime` (L2) may depend on `Core` and on **nothing above it** —
    not `World`, `EngineRuntime`, `GraphicsRHI`, `ForgeBackend`, `RenderCore`,
    `Renderer`, a Framework module, or a project — and it is authored without
    the foundation math capability in both manifests, so no foundation include
    root reaches its command line. `World` (L5) **may** depend on
    `ObjectRuntime`: that edge points downward and needs no exception.
    `Tests/Architecture/verify-foundation-boundary.ps1` reads both authored
    manifests and fails on a forbidden include or reference edge, on the math
    capability, and on a shared-ownership smart pointer in any of the module's
    public headers; `verify-world-vocabulary.ps1` covers the module for
    gameplay vocabulary alongside `World`, `RenderCore`, and `Renderer`.
19. **No entity may become an `Object`.** L2 supplies typed objects to the tiers
    above it; L5 entity storage stays slot-based, contiguous, and free of
    virtual dispatch and per-entity allocation. An object may *own* an entity
    and hold its `EntityId`; it may not *be* one. ADR-0011 rejected the
    alternative explicitly, and reopening it means reopening the component-system
    question ADR-0008 deferred.
20. **The object tier adds no ownership mechanism.** A reference between objects
    is an `ObjectId` validated on use — convention 1 below, a generation-checked
    value handle — and an owned object sits under convention 2 as a
    `Core::Owned<T>` held by the table. There is no strong pointer type, no weak
    pointer type, no reference counting, and no garbage collector at any layer.
17. A test-only host (for example `Engine/Tests/HeadlessHost`) must drive a
    module through only its public contracts and must never link into a
    shipping target. `Tests/Architecture/verify-foundation-boundary.ps1`
    enforces this by reading the build manifests directly and failing if a
    shipping target's `Sources` reference a test-only host or its test
    doubles (for example `NullGraphicsDevice`).

## The Forge boundary

The physical submodule lives under `Engine/Foundation/TheForge` because it is foundational, but it is still external upstream source. Physical location does not grant other modules permission to depend on it.

```mermaid
flowchart LR
    Adapter["ForgeBackend private translation"] --> PublicAPI["GraphicsRHI public contracts"]
    Adapter --> Forge["The Forge API"]
    Host["Launcher private FoundationHost"] --> Forge
    Consumers["Engine / Framework / Projects / tests"] --> MathGateway["Core public Math.h"]
    MathGateway --> MathHeader["Pinned MathTypes.h"]
    Game["Framework and Projects"] --> PublicAPI
    Game -. forbidden .-> Forge
```

The math edge is an exact-file, exact-header, alias-only exception. Scanners must
canonicalize paths and reject every other include containing `TheForge`, any
`Common_3/**` path, or bare `MathTypes.h`. A directory-wide Core allowance must
not be inferred. The gateway's transitive declarations are not a supported
surface.

If The Forge lacks a capability, first decide whether the capability belongs in:

- a private `ForgeBackend` extension;
- an engine-owned public graphics contract;
- a high-level renderer feature;
- or an upstream contribution to The Forge.

Do not expose a Forge type simply to avoid writing a translation layer. The sole
exception is the approved type-identical math allowlist, where adding wrapper
storage or conversions is itself forbidden by ADR-0006.

FoundationHost may adapt the selected application lifecycle, including The Forge
device-reset and Android surface lifecycles, but it must not expose a host API or
a graphics API. A Windows device reset ends the current JetEngine runtime session
and lets The Forge recreate the window and invoke Init/Load for a new session;
normal resize preserves the existing session. Android `TERM_WINDOW` is different:
it unloads and clears only window-bound resources with `SurfaceRecreated`, then a
later `INIT_WINDOW` binds and loads a new surface while the same runtime session
and Sandbox World remain alive. Final `Exit()` is the Android session-shutdown
authority.

The Android integration edges are therefore exactly:

- `Launcher/Private/FoundationHost` to The Forge application callbacks and the
  public EngineRuntime/ForgeBackend adapters;
- `ForgeBackend/Private` to The Forge renderer and platform window conversion;
- generated packaging to the upstream Activity/scaffold as copied inputs.

There is no edge from Android or any non-math The Forge capability into Core,
Framework, Projects, or a public Runtime contract. The only foundation edge into
Core is the pinned math header through the exact public gateway.

## Data crossing layers

Preferred cross-layer data:

- immutable descriptors;
- stable identifiers and generation-checked handles;
- value types with explicit ownership;
- snapshots or command queues;
- narrow interfaces owned by the consuming layer.

GPU handles are opaque values whose native allocations are owned by the private
backend. `FrameContext` and its command list are borrowed only for one render
callback; submission/discard invalidates them.

Discouraged cross-layer data:

- mutable global state;
- backend pointers;
- gameplay object graphs passed to rendering;
- public headers that include an implementation dependency;
- callbacks whose lifetime is not documented.

## Pointer and ownership conventions

Ownership must be visible in the type, not left to convention alone. In order
of preference:

1. **Domain/game objects -> generation-checked value handles, never
   pointers.** Entities, worlds, and GPU resources are referenced by
   `EntityId`/`WorldId`/`GraphicsHandle`-style value handles (ADR-0008), not
   by pointer or reference into storage. No public `World` operation may
   return a pointer or reference into entity storage.
2. **Single ownership -> `Core::Owned<T>` (`std::unique_ptr<T>`).** Use it at
   true single-owner boundaries: a member that constructs and tears down what
   it holds (for example `EngineRuntime`'s impl pointer, `WorldContext`'s
   world slot, or the graphics device/runtime owned by the launcher host).
   See `Engine/Source/Runtime/Core/Public/RuntimeResult.h`.
3. **Non-owning reference -> raw pointer or `Core::Borrowed<T>`, bounded by
   an explicit guarantee.** A raw pointer or reference is a borrow: the
   pointee's lifetime is owned elsewhere, and every borrow is only valid
   inside a stated scope — a single call, a single frame (for example
   `FrameContext::commandList`), or a documented outlives-relationship (for
   example `SceneRenderer::device_`, valid because the device outlives the
   renderer that holds it). A borrow must never be stored past the scope that
   was given that guarantee, and it must never be the thing responsible for
   release. `Core::Borrowed<T>` is the call-scoped flavor of this and is
   preferred where the wrapper adds clarity, such as a public module
   contract; a bare raw pointer is acceptable where the non-owning contract
   is already obvious from context, such as `ForgeBackend` resource views.
4. **Raw pointer as owner is a last resort, not a default.** Reach for a
   value handle first, then `Core::Owned<T>`, then a borrowed
   reference. Only fall back to a raw pointer that owns its pointee when none
   of the above fit that specific case, and when you do, the owning type must
   document in a comment which code path calls the matching release/destroy
   and under which condition. An undocumented raw-pointer lifetime is a
   review blocker, not a style nit.

`std::shared_ptr`/`std::weak_ptr` are not used anywhere in the engine.
Reference counting hides ownership and lifetime in the type signature and
conflicts with the "no hidden globals, no GC" stance in ADR-0008,
[ADR-0011](Decisions/0011-object-runtime-and-owned-object-model.md), and
[08-core-lifecycle-design.md](08-core-lifecycle-design.md). ADR-0011 reached
the same conclusion for the object tier from a second direction: with explicit
ownership, the strong/weak distinction has nothing left to express, because a
stale `ObjectId` is already a checked rejection rather than undefined
behaviour. If a use case
seems to need shared ownership, redesign around a single owner or a value
handle instead; treat introducing `shared_ptr` as the kind of boundary
exception that needs an ADR under "Handling an exception" below.

## Handling an exception

A requested dependency that violates these rules requires an ADR. The ADR must explain:

1. why an existing boundary cannot satisfy the use case;
2. the direction and lifetime of the new dependency;
3. alternatives considered;
4. migration or removal strategy;
5. how the dependency will be tested automatically.

## Accepted remediation authority of 2026-10-31

ADR0012–0018 are Accepted with repository-owner approval, and Constitution4.0.0 incorporates the exact read-only cooked-byte role. [Feature010](../../specs/010-architecture-remediation/plan.md) distinguishes the accepted target from current source; no production migration is claimed by this documentation sync. Current API examples above describe legacy implementation where the accepted target has not landed.

The accepted target restricts session object clients to request/resolve access, reserves apply authority to the sequencer and expires close access before World release. A documented ObjectRuntime-only atomic dispenser issues nonreused domains; it owns no object graph. World:Object stage3 and EntityId widening remain deferred.

Compile direction is `ForgeBackend -> GraphicsRHI`, with Launcher choosing the device; RHI never depends on its implementation. `Asset -> Core`, `AssetCooker -> Asset/Core`, `RenderCore -> Asset/GraphicsRHI`, and `EngineRuntime -> Asset` are the accepted content edges. Host injects the Asset-owned public byte source; Runtime never depends on Programs. The private source may use only public `Common_3/Utilities/Interfaces/IFileSystem.h` for read-only cooked bytes, with native types and source-content writes prohibited from public/runtime consumers.

[Session/World demand lifecycle](../../specs/010-architecture-remediation/contracts/asset-session-lifecycle.md) requires service initialization before OnInit, scope closure before World release, owner-thread completion after transition/before Tick, and cancellation/drain before service/host teardown. New worker behavior, input event integration, generic bindings and checked view results remain source tasks with native PC/Android and physical-device gates. Current same-frame snapshot and reverse-Z rules survive; jobs/publication/retention changes still need their separate later decisions.

## Feature010 implementation checkpoint

Shared ownership/source/target metadata now lives in `Scripts/Build/JetEngineModules.psd1`; both platform generators and graph consumers use `ResolveJetEngineBuildGraph.ps1`. Windows resolution does not read/probe Android tools. ObjectRuntime remains L2/Core-only, with restricted client access, owner-controlled apply, expiring close access and 16-byte domain-scoped ObjectId (ADR0012/0013). EngineRuntime sequences object flush before entity release/transform settlement; closing requests drain before World memory release. World:Object stage3 and World/EntityId layout remain deferred. Numeric safety follows NV1; GPU surface unload waits before renderer release. This checkpoint does not close input/content/device P1 obligations.

## Native input acquisition (ADR0019)

Launcher/Private/FoundationHost owns NativeInputAdapter on the native owner
thread. Windows subclasses the borrowed host window; Android composes public
native-app-glue callbacks and delegates a thin native entry through public
RUN_APPLICATION_MAIN. The Forge still owns the window, loop, queue consumption
and host lifecycle. Detach callbacks before session teardown; no native types or
IDs enter Application/Runtime/game contracts. The upstream pin is unmodified.
This is platform adaptation at L4, not a new Core or Runtime dependency.

## Feature013 Phase 3-4 source checkpoint (2026-11-06)

Phase 3 direct-Level v2 startup/tool/boot/closure/provider behavior is verified in
[US1 evidence](../../specs/013-level-centric-management/evidence/us1-startup.md).
Phase 4 implements the L6 invocation-bound manager and identical game/object
getters, verified across the final compiler/platform checkpoint in
[US2 evidence](../../specs/013-level-centric-management/evidence/us2-manager.md).
The accepted target paragraphs above include later work: full replacement/fault
acceptance, dynamic AssetId admission, source migration and final production
resource/lifecycle acceptance remain subsequent tasks. Older foundation-checkpoint
paragraphs are historical and do not override this later source checkpoint.

The manager adds no owner, pool, native public include, Core responsibility or
upward edge. One application arena records the exact outer callback/object issuer;
manager values capture its epoch/qualification/permission ceiling without allocating
validation slots. Candidate intents reuse native staging/history; lookup and
visibility remain restricted to that candidate. Copied Level status reports an
included unadmitted asset as Unloaded without admitting a slot. Dynamic load/preload
of such assets is still a later increment. Existing eager/World-root paths retain
their original identities and semantics; no production content migration is implied.
