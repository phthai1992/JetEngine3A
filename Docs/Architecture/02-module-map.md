# Module Map

## Status

- Maturity: proposed module boundaries (`World` and `EngineRuntime` rows implemented per [ADR-0007](Decisions/0007-engine-owned-world-lifetime.md); `World`'s entity and transform storage implemented per [ADR-0008](Decisions/0008-handle-based-entity-core.md); the `RenderCore`, `Renderer`, and `EngineRuntime` render rows implemented per [ADR-0009](Decisions/0009-render-scene-boundary.md) by 006-render-scene-boundary; the surface depth buffer and the engine's one depth convention added to the `GraphicsRHI`, `ForgeBackend`, `RenderCore`, and `Renderer` rows per [ADR-0010](Decisions/0010-depth-buffer-reverse-z.md) by 007-depth-reverse-z — rendering is no longer colour-only)
- Scope: Engine and Framework
- Last reviewed: 2026-08-15

## Engine modules

Layer numbers refer to [09-runtime-layers.md](09-runtime-layers.md), which is the
authority on which layer a responsibility belongs to. The Engine product area
spans five layers; being "in Engine" does not decide placement.

| Layer | Module | Owns | May depend on | Must not own |
|---|---|---|---|---|
| L1 | `Core` | Fundamental types, diagnostics, memory policy, serialization primitives, jobs, and the exact public math alias gateway | Standard library; pinned `Common_3/Utilities/Math/MathTypes.h` only through `Core/Public/Math.h`; explicitly approved small foundations | Graphics, renderer/resource/command/swapchain types, windowing, application host, Android-native types, gameplay, assets, wrapper math storage or conversion layers |
| L1 | `Platform` | OS, filesystem, time, threads, process abstraction | `Core`; private platform implementations | Renderer and gameplay policy |
| L1 | `Application` | Contract types that cross the host boundary — `FrameTime`, `InputSnapshot`, the raw input boundary — today the module's entire content; window and event contracts as consumers appear | `Core`, `Platform` | World, Actor, GameMode; the application loop, which stays with the foundation host (The Forge `IApp` inside `Launcher`) |
| L2 | `ObjectRuntime` | The object tier: the generation-checked `ObjectId` value handle, the `Object` base with a virtual destructor, the `ObjectTable` that owns or names every object and applies destruction at a safe point, class-level identity (`ClassInfo`, `JET_OBJECT_BODY`/`JET_OBJECT_IMPL`, `Cast`, `IsA`), and the explicitly populated `ClassRegistry` that turns a configured type name into an instance | `Core` only | A garbage collector; strong or weak pointer types; property reflection, serialization, or code generation; a global or ambient table; per-object tick or message dispatch; object names, outers, or packages; gameplay vocabulary; any dependency on a module above it |
| L3 | `Asset` | Asset identifiers, registry, loading/caching contracts, cooking boundary | `Core`; host injects the Asset-owned byte source under accepted ADR0016 | Gameplay components, native IO and rendering policy |
| L3 | `GraphicsRHI` | Engine-owned GPU resource and command contracts | `Core` | The Forge public types and scene rendering |
| L3 | `ForgeBackend` | Translation from `GraphicsRHI` contracts to The Forge; private late-bound presentation-surface binding, including every backend coordinate-convention quirk; the per-surface depth buffer and the comparison half of the depth convention (compare function, clear value, depth format), none of which is public | `Core`, `GraphicsRHI`; The Forge and platform window types in `Private/**` only | Gameplay, asset policy, public Forge/Android types, native-window ownership |
| L3 | `RenderCore` | Render-scene data — the immutable per-frame snapshot (`RenderView`, `RenderItem`, `RenderScene`), the builder that fills it, and the view/projection matrix helpers — and later shaders, materials, meshes, and render resources | `Core`, `Asset`, `GraphicsRHI` | `World`, Framework, or project dependencies; camera semantics; game rules |
| L3 | `Renderer` | Frame construction from a `RenderScene` snapshot, and later visibility, lighting, shadow, post-processing | `RenderCore`, `GraphicsRHI`, `Core` | `World` dependencies; actors and game-specific components; traversal of gameplay storage |
| L3 | `PhysicsCore` | Physics-world and query interfaces, backend boundary | `Core` | Character rules and gameplay damage |
| L3 | `AudioCore` | Audio device, resources, voices, mixer boundary | `Core`, `Asset` | Music state and gameplay cues |
| L5 | `World` | The `World` container, its lifecycle phase, accumulated time, the deferred-release queue, and entity storage: generation-checked `EntityId` handles, one implicit transform record per entity, one drawable record per entity, the parenting and transform-propagation rules over them, and the extraction pass that pushes drawable entities down into a render-scene builder | `Core` (including the `Core/Public/Math.h` gateway), `Application`, and the `RenderCore` public contract | Game mode, controller, pawn, camera, or any other gameplay rule; view semantics; GPU resources; which entity the player sees through |
| L4 | `EngineRuntime` | Engine session lifecycle, the `WorldContext` slot that sequences World transitions, the nine named frame phases, session/surface state, diagnostics, the `IGameInstance` play-session contract, the single reused `RenderScene` buffer, the per-frame resolution of the game's viewpoint into view and projection matrices, and the session's one `ObjectTable` and one `ClassRegistry`, flushed as step 1 of `DeferredRelease` | `Core`, `ObjectRuntime`, `Application`, `World`, `GraphicsRHI`, `RenderCore`, `Renderer`; accepted target adds `Asset` for session demands | Specific game rules; Framework implementations; GPU resource ownership; simulation logic |

## Framework modules

### Implemented Feature013 ownership (ADR-0026)

[ADR-0026](Decisions/0026-level-centric-management.md) was accepted for all affected
scopes on 2026-11-05. [Closure](../../specs/013-level-centric-management/closure.md)
records completed T001-T110 and final same-source Windows/MuMu verification.

| Owner | Accepted Level-centric responsibility / unchanged boundary |
|---|---|
| EngineRuntime (L4) | Tagged generic Level-root callbacks, fresh-World opening, dynamic AssetId-to-slot/attempt mapping and the existing single 64-record session history across World resets; no Framework schema. |
| World (L5) | Existing technical groups/membership/generations/extraction gate; no authored main-screen policy or new identity layout. |
| GameFramework (L6) | One checked non-owning PlayLevelManager from PlayGame/PlayObject, exact invocation epoch/outer issuer/permission ceiling, managed lifecycle and public Host provider seam with complete ContentSessionLease forwarding. |
| SceneFramework (L6) | Versioned Level population/main-only opening semantics, codecs and charged plans through public contracts; no native apply authority or second World. |
| Asset / RenderCore / Renderer (L3) | Generic catalog/envelope/Level-to-Level edge integrity and existing byte/claim/packet/fence lifetimes; no gameplay interpretation or native World/Level handles. |
| Framework WorldLevelTool / Launcher / Projects | Host-only versioned source/config/manifest/migration policy, tagged boot composition and project-owned independent proofs/content/registrations. Runtime never imports source. |

Sixteen concurrently admitted populations include persistent slot zero; drained
associations can be reused without a historical asset quota. Four preparation owners,
the unique 4 MiB source pool and all aggregate limits remain. Finite independent v1
proofs passed before shared extraction; dynamic admission, the ordinary public
manager, Level-v2 migration and preload/presentation are implemented. No new module
or compile edge was added.

### Accepted Feature012 ownership additions (partial delivery)

[ADR-0025](Decisions/0025-authored-worlds-and-additive-levels.md), accepted
2026-11-03, extends the existing owners without changing identity layouts or
creating a second simulation World. These are target responsibilities, not
claims that LevelStreaming source is already implemented.

| Owner | Accepted addition / boundary |
|---|---|
| World (L5) | Native Level groups, world-qualified generation handles, entity membership and publication/visibility extraction gates; no gameplay schema/hooks. |
| EngineRuntime (L4) | Deferred startup, per-slot request/status reconciliation and Asset scope control at WorldTransition/DeferredRelease; no Framework dependency. |
| GameFramework (L6) | Checked PlayLevel values, managed membership, selective hooks and lower-owned public Host factory/provider interfaces. |
| SceneFramework (L6) | World/Level schemas, explicit codecs and charged immutable prepared plans; public GameFramework/Asset/Core contracts, no native apply authority. |
| Asset (L3) | Counted catalogs and generic JETCOOK2 envelope/DEPS validation; no gameplay body interpretation. |
| RenderCore / Renderer (L3) | Explicit lower-owned residency claims and packet/submission pins, qualified observations and real-fence retirement; no native Level handles. |
| Framework WorldLevelTool (host program) | Private toml++ v3.4.0/TOML 1.0 and INI parsing, source operations and definition cooking through public SceneFramework/Asset contracts. |
| Projects / Launcher | Project-owned content/config/prototypes and thin source factories; bootstrap owns the application source/catalog across sessions and honors its bounded reservation. |

The source owns the unique 4 MiB plan/config/boot reservation from the existing
CPU allowance. The adapter owns a fresh provider per session; copied checked
views borrow the existing arena and do not retain it. Native/group/CPU cleanup
must certify safety before reuse; GPU obligations may retire independently.
Shared SceneFramework/WorldLevelTool source extraction remains gated on actual
Sandbox and ContentValidation prototype proof (T007–T009). Prototype harnesses
and host parser capability are setup only, with no shipping test linkage.

| Module | Owns | May depend on | Must not own |
|---|---|---|---|
| `GameFramework` | Accepted ADR-0024 target: PlayObject five-hook lifetime, checked PlayWorld facade, PlayGame, explicit type catalog, application validation arena and private IGameInstance session adapter; implemented | Ordinary public Core/Application/ObjectRuntime/Asset contracts; private integration through public World/RenderCore/EngineRuntime contracts; separate Host source header | Native World ownership/sequencing, native registry apply authority, rendering/IO policy, backend-specific graphics, concrete project rules, general components/reflection/GC |
| `SceneFramework` | Scene composition and scene serialization policy — what a level contains and how it persists | `GameFramework`, `Asset` public contracts | GPU resource creation; the transform hierarchy and render-scene extraction, which belong to the World Runtime layer per [09-runtime-layers.md](09-runtime-layers.md) |
| `CharacterFramework` | Pawn/Character movement concepts and gameplay-facing collision | `GameFramework`, `PhysicsCore`, input contracts | A specific game's player behavior |
| `ScriptingFramework` | Script component lifecycle and gameplay API exposure | `GameFramework`, approved scripting runtime boundary | Engine internals and raw backend types |

The Framework modules beyond `GameFramework` are optional planning boundaries. They should only become build targets when implementation pressure justifies the split.

### Accepted Feature011 owner allocation

[ADR-0024](Decisions/0024-playobject-and-playworld-gameplay-layer.md), accepted
2026-11-02, extends the rows above with the following target responsibilities.
Production implementation and native matrices are complete;
[tasks](../../specs/011-playobject-lifecycle/tasks.md) track application/capture
acceptance separately.

- ObjectRuntime owns generic default-accept admission/request hooks and checked
  initialized creation, retaining Core-only dependencies, one 16-byte ObjectId
  and four-field ClassInfo. It delivers no gameplay lifecycle.
- EngineRuntime owns IGameInstanceSource, post-BeginPlay readiness, checked
  World/session cleanup disposition and graphics-free visual-status validation.
  It retains unsafe candidates/closing ownership and gates native release.
- GameFramework owns the application arena, copied checked views, logical
  object lifetime, bounded dispatch and two-pass Stop/Release. The private
  session adapter belongs here; concrete behavior and PlayGame specializations
  belong to each project.
- Launcher bootstrap owns the selected source across Init/Exit; Runtime borrows
  it. No reference counting or global current-World provider is introduced.
- RenderCore owns technical observation values; Renderer owns bounded
  device/surface-qualified display feedback. Neither depends on EngineRuntime,
  World or Framework. Existing resource caches/leases/fences retain ownership.

PlayObjects is opt-in alongside Legacy in the same project modules and the one
Launcher. Ordinary authoring headers do not require World/ObjectTable/RHI;
Host integration is a separate surface. TestSupport may be consumed only by
Framework-owned test targets, with no shipping test linkage.

### Core math dependency

The approved edge is one-way:

```text
Engine / Framework / Projects / programs / tests
  -> Engine/Source/Runtime/Core/Public/Math.h
      -> pinned Common_3/Utilities/Math/MathTypes.h
```

The gateway exposes only `Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`,
`MatrixTransform`, and `Transform` under `JetEngine::Math`.

Only authored targets that compile the gateway or an approved consumer receive
the foundation math include-root capability. `ForgeBackend` and
`FoundationHost` remain private adapters for graphics and application lifecycle;
the Core math edge does not depend on either adapter and does not authorize their
types in public contracts.

## Programs

| Program | Purpose |
|---|---|
| `ProjectTool` | Create, discover, validate, and inspect projects |
| `AssetCooker` | Convert source content into platform runtime data |
| `ShaderCompiler` | Invoke the FSL pipeline and manage shader build metadata |
| `Launcher` | Select a project, construct EngineRuntime, start its game module, and privately host the sole cross-platform The Forge `IApp` entry (`JetEngineApp`) through `FoundationHost` |

Programs consume Engine modules. Runtime modules must never depend on Programs.

## Android host and generated build flow

Android is an additive private host/backend integration, not a new Engine or
Framework dependency. The Android framework and the copied, unmodified upstream
`ForgeBaseActivity` reach the existing `JetEngineApp` through The Forge's
NativeActivity/native-app-glue and Android OS layer. `JetEngineApp` owns the
runtime session and borrows the current surface value only during the
foundation callback interval. It passes that value across the narrow
engine-owned scalar adapter; only `ForgeBackend/Private` converts it to
`ANativeWindow*` and constructs Vulkan presentation resources.

```mermaid
flowchart LR
    Android["Android framework"] --> Activity["Generated upstream ForgeBaseActivity copy"]
    Activity --> Native["The Forge NativeActivity / native-app-glue"]
    Native --> Host["Launcher private JetEngineApp"]
    Host --> Runtime["EngineRuntime + Sandbox World"]
    Host -->|"borrowed uintptr_t surface value"| Backend["ForgeBackend private binding"]
    Backend --> Vulkan["The Forge Android Vulkan renderer"]
```

The Activity, solution/projects, Gradle workspace, shader output, staging tree,
native libraries, and APK are generated below ignored build roots. Authored
Android ownership is limited to the build manifest/generator, Gradle/manifest
overlays, staging logic, private host policy, private backend adapter, tests,
and documentation. Core gains only the ADR-0006 pinned math-header dependency;
Framework, Projects, and public Runtime contracts consume its alias gateway.
None gains an Android, graphics, renderer, host, resource, command, swapchain,
window, or other non-math The Forge dependency.

## Project module

Each game begins with one primary module named after the project. Additional game modules should only be introduced when they provide a stable independent feature or materially improve build isolation.

The primary project module owns:

- startup registration;
- concrete GameInstance and GameMode selections;
- game-specific actors, components, and systems;
- mapping between project content and gameplay types.

## Public and private structure

When source implementation begins, every compiled module should use this shape:

```text
ModuleName/
├─ Public/      Headers forming the supported cross-module contract
├─ Private/     Source and headers hidden from other modules
├─ Tests/       Module-level tests
└─ README.md    Ownership, dependencies, lifecycle, and invariants
```

Files under `Private` must never be referenced by another module. A public header must not expose a private dependency's types through parameters, return values, inheritance, or data members.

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

## Feature010 content source checkpoint (2026-11-01)

AssetSessionService owns bounded CPU demands, scoped delivery and validated
payloads. EngineRuntime owns its lifecycle and transition/Pump order. Launcher
injects a bounded read-only worker plus generated project/content/shader metadata.
AssetCooker is a Windows host tool used for both target platforms, never a runtime
dependency. RenderCore owns the scoped typed GPU cache over GraphicsRHI; Renderer
owns declared pipeline/batch submission. World copies opaque mesh/material IDs
only. ForgeBackend owns native allocation, binding translation, upload/fence
completion and physical retirement. No built-in project geometry/shader path
remains. Full P1 acceptance still requires the artifact/device-matched ledger;
this checkpoint does not open P2 storage, jobs or retention work.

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
