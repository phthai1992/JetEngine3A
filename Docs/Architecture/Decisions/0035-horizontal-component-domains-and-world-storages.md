# ADR-0035: Horizontal Component Domains and Fixed-Slot Typed World Storages
- Status: Accepted
- Date: 2026-12-01
- Owners: `World`, `GameFramework`, `SceneFramework`
- Supersedes: partially ADR-0008 (removes the two-consumer deferral for additional technical entity storages in `World`), ADR-0009 (moves drawable storage onto the first typed `WorldStorage` channel), ADR-0024 (narrows `PlayWorldState` to a generic lifecycle/domain coordinator), ADR-0027 (replaces concrete component special-casing in `PlayWorldState` and `PlayComponentDispatcher` with `IComponentDomain` registration)

## Context
Adding concrete components (`StaticMeshComponent`, `CameraComponent`) currently requires mutating `PlayWorldState` (>115 methods, 42 fields, 7 `friend` classes), `PlayVisuals.cpp` (1,428 LOC), and `PlayComponentDispatcher` concrete type branches, while `World` hardcodes `Drawable` directly and M8 Slice 3 is about to add 4 more concrete components (`DirectionalLight`, `PointLight`, `SpotLight`, `SkyLight`) followed by Physics, Audio, and Animation. Without horizontal extension seams at L5 and L6, every new component family causes shotgun surgery across core coordinators and bloats hot-path records.

## Decision
1. **Zero New Module DAG Edges & User-Facing Ergonomics Preserved**: No new module dependencies are added to `Scripts/Build/JetEngineModules.psd1`. L6 keeps Unreal-like `PlayObject` / `PlayComponent` authoring ergonomics for game developers; L5 `World` keeps 12-byte generational `EntityId` slots, `LevelId` groups/visibility, and transform hierarchy + `SettlementWork` without introducing UObject, GC, or reflection.
2. **L5 `World` Fixed-Slot Typed Technical Storages (`IWorldStorage` / `WorldStorage<T>`)**:
   - `World` owns only Entity lifetime, Level visibility/closing, Transform hierarchy, and a **fixed-capacity array of technical storage channels** (`kMaxWorldStorageChannels = 32`, indexed by dense `WorldStorageSlot` assigned once at registration).
   - Lookup is **O(1) direct array indexing** (zero `std::unordered_map`, zero per-entity heap allocation, zero per-entity `virtual` calls in tick or extraction). Each storage owns a contiguous sparse-to-dense pool of fixed-cap POD/value records.
   - `World` invokes coarse lifecycle hooks (`OnEntityDestroyed`, `OnLevelClosing`, `ClearAll`) on registered channels only during deferred release, level close, or World teardown.
   - `DrawableStorage` becomes the first typed channel (replacing hardcoded `renderContent_` methods on `World`); future channels (`LightStorage`, `SkyLightStorage`, `PhysicsBodyStorage`, `AudioEmitterStorage`) attach without modifying `World` core logic.
3. **L6 `GameFramework` Decoupled `IComponentDomain` Registry**:
   - Narrow `PlayWorldState` to an Entity/Object/Component lifecycle coordinator owning only `ObjectId`/`EntityId` records, command queues, and a fixed-capacity registry mapping component family IDs to `IComponentDomain*`.
   - `PlayWorldState` and `PlayComponentDispatcher` MUST NEVER reference concrete leaf component types (`StaticMeshComponent`, `CameraComponent`, `LightComponent`, etc.) and eliminate the multi-class `friend` spiderweb (`<= 2` internal test/access friends maximum).
   - Each component family owns its own contiguous data pool and domain adapter (`StaticMeshDomain`, `CameraDomain`, and future `LightDomain`, `SkyLightDomain`, `PhysicsDomain`, `AudioDomain`) implementing narrow coarse hooks: `BindWorld`, `UnbindWorld`, `OnOwnerClosing`, `OnComponentDetach`, `OnLevelClosing`, `FlushPending`, and `CollectDiagnostics`.
   - Component public facades (`StaticMeshComponent`, `CameraComponent`) resolve their owning domain directly via a narrow `PlayComponentHost` / `DomainAccess` handle rather than calling typed methods on `PlayWorldState`.
4. **Ownership, Threading & Teardown**: `World` owns registered `IWorldStorage` slots (destroyed in reverse registration order after entity release); `PlayWorldState` owns registered `IComponentDomain` instances (unbound in reverse order before `World` closes). All domain registration happens once at session/world initialization on the main thread; hot-path iteration stays strictly contiguous and allocation-free.
5. **Pre-1.0 Clean Breaking Changes**: Remove legacy typed visual/mesh/camera methods from `PlayWorldState` and legacy hardcoded drawable helpers from `World` rather than retaining compatibility shims; update `GameFramework`, `SceneFramework`, `Sandbox`, and tests in lockstep.

## Consequences & Verification
- **Trade-offs**: One coarse virtual call per registered domain/storage on entity destroy or level close (nanosecond-level, outside inner loops) in exchange for zero concrete-type coupling and improved cache locality (dense per-domain arrays instead of a bloated shared `Record` struct).
- **Verification**: Enforced by `Tests/Architecture/verify-architecture.ps1` (including `verify-structural-health.ps1` coordinator-decoupling & `friend`-count checks), `Scripts/Verify.ps1 -Tier Fast -Module World`, `Scripts/Verify.ps1 -Tier Fast -Module GameFramework`, `Scripts/Verify.ps1 -Tier Fast -Module SceneFramework`, and `Scripts/Verify.ps1 -Tier PR`.
