# JetEngine Design & Planning Guidelines

Practical engineering guidance for planning features, authoring [Design Notes](../Designs/README.md), and reviewing C++ changes targeting an AA-to-AAA engine for external game developers.
Subordinate to [RULES.md](RULES.md) (Constitution 5.0.0) and accepted [ADRs](Decisions/README.md): never override a rule, ADR, or resource ceiling for convenience.

## Priority Order (Strict)

When trade-offs arise during planning or design, higher-priority principles ALWAYS win over lower ones:

1. **Architecture Boundaries & Invariants** — obey module DAG (`L7 -> L0` in `Scripts/Build/JetEngineModules.psd1`), `Public/` vs `Private/` containment (`FilamentBackend/Private/**`, `Platform/Private/**`), and pure C++ STL-only `Core`.
2. **Memory Safety, Ownership & Bounded Resources** — prevent leaks, use-after-free, and unbounded growth before optimizing anything else.
3. **Performance & Hot-Path Discipline** — keep per-frame and worker paths allocation-free, cache-friendly, and free of avoidable stalls.
4. **Selective C++ SOLID (SRP, ISP, OCP, DIP)** — keep coordinators focused, interfaces narrow, and extension axes open-closed *without* turning hot paths into virtual OOP graphs.
5. **Engine-Idiomatic Patterns Only** — use proven AA/AAA C++ engine patterns at coarse boundaries and data-oriented pools on hot paths; never import speculative App/Enterprise GoF OOP.

---

## 1. Memory Safety & Leak Prevention Checklist

- **Single clear owner**: every heap allocation, handle pool, native OS/GPU resource, and worker thread has one explicit owner and deterministic teardown order.
- **RAII & no reference cycles**: prefer `std::unique_ptr`, value semantics, or generational handles over `std::shared_ptr`. Never create cyclic ownership across subsystems.
- **Explicit borrow invalidation**: raw pointers, views, and spans passed across boundaries must document lifetime and invalidation rules ([RULES.md](RULES.md) Principle V).
- **Atomic failure rollback**: multi-step initialization or resource admission must release all partial allocations on failure (zero partial admission, no leaked handles/counters).
- **Async & GPU retirement**: never free buffers while a worker thread or GPU frame still references them; release only after worker cancellation acknowledgement or GPU fence completion.
- **Bounded everything**: every queue, cache, pool, and demand list has an explicit cap aligned with [resource-budgets.md](../Validation/resource-budgets.md); return typed errors (e.g. `CapacityExceeded`) rather than silently growing unboundedly.

## 2. Performance & Hot-Path Discipline (Two-Tier Rule)

AA/AAA C++ engines combine clean extensibility with maximum throughput by strictly separating two tiers:

- **Coarse Boundary Tier (Startup / Registration / Per-Phase / Teardown)**: narrow virtual interfaces (`IEngineSubsystem`, `IComponentDomain`, `IRenderBackend`, `IAssetCookerRegistry`) and fixed-capacity `TypeId`/slot registries (`O(1)` array index, ~1 virtual call per subsystem/domain per phase — nanoseconds).
- **Hot-Path Tier (Per-Entity / Per-Component / Per-DrawItem / Per-Frame)**:
  - **Zero per-frame heap churn**: avoid `new`/`delete`, transient `std::vector` growth, `std::unordered_map`, or `std::string` allocations in per-frame update/extract/render loops; pre-allocate pools or reuse scratch buffers.
  - **Data locality & compact layouts**: store hot-path entities, technical storages, and render items in contiguous dense arrays indexed by compact handles (`EntityId`, typed GPU handles); keep record structs compact and aligned.
  - **Zero per-item `virtual` dispatch**: avoid per-entity `virtual` calls, `std::function` captures, or deep pointer chasing inside inner loops.
  - **No main-thread blocking or GPU stalls**: keep file/decode I/O off the main thread; apply backpressure instead of steady-state whole-device `WaitIdle` or lock contention.
  - **Measure before tuning**: optimize based on profiler/budget evidence; performance work never excuses breaking admission caps or ownership contracts.

## 3. Selective C++ SOLID & Horizontal Extension Seams

Vertical layer isolation (`L7 -> L0`) prevents upward leaks; **Horizontal Extension Seams** prevent shotgun surgery when adding new features:

- **SRP (Single Responsibility)**: separate orchestration/lifecycle from domain data, simulation (`World`/`EngineRuntime`) from rendering (`RenderCore`/`FilamentBackend`), shared residency/scheduling infrastructure from per-resource-type pools, and authoring tools from shipping runtime.
- **ISP (Interface Segregation)**: keep public interfaces narrow and consumer-focused (e.g., [ADR-0031](Decisions/0031-scene-resource-render-backend-and-filament.md) for render contracts and [ADR-0036](Decisions/0036-runtime-subsystem-registry-and-narrow-game-contracts.md) for `IGameInstance` optional capabilities). Never bolt optional subsystem hooks onto a core user-facing interface as default `Unsupported` stubs.
- **DIP (Dependency Inversion)**: higher layers depend on `Public/` contracts, immutable descriptors, or typed handles; concrete backend/OS/subsystem implementations stay in `Private/` and are wired once at the Composition Root (`Launcher`).
- **OCP via Registration & Composition (The 3 Engine Extension Axes)**:
  1. **Components & World Technical Data ([ADR-0035](Decisions/0035-horizontal-component-domains-and-world-storages.md))**: register new component families as independent `IComponentDomain` pools (L6) backed by fixed-slot `O(1)` dense `WorldStorage` channels (L5). Coordinators (`PlayWorldState`, `PlayComponentDispatcher`, `World`) MUST NEVER branch on concrete leaf component types.
  2. **Runtime Subsystems ([ADR-0036](Decisions/0036-runtime-subsystem-registry-and-narrow-game-contracts.md))**: keep core Session/Surface/WorldTransition state machines explicit and deterministic inside `EngineRuntime`, while plugging services (`PhysicsCore`, `AudioCore`, Animation, Scripting, user subsystems) through fixed-capacity `SubsystemRegistry` (`IEngineSubsystem`) wired at `Launcher`.
  3. **Assets & GPU Resources ([ADR-0037](Decisions/0037-open-asset-type-registration-and-typed-gpu-pools.md))**: keep `Asset` residency and `AssetCooker` open via `AssetTypeId` (FourCC) + `IAssetCookerRegistry` (for 30+ asset types), while keeping GPU `RenderBackend` contracts strongly typed and splitting `RenderCore`/`FilamentBackend` into shared Ledger/Upload Scheduler + independent per-type resource pools.

## 4. Engine-Idiomatic Patterns (AA/AAA) vs. App/GoF Anti-Patterns

| Prefer (Engine-Idiomatic C++) | Use For | Reference |
| --- | --- | --- |
| **Handle / Generational Dense Pool** | Entity, asset, and GPU resource identity with cache locality and zero GC/dangling pointers | [ADR-0008](Decisions/0008-handle-based-entity-core.md) |
| **Fixed-Slot Typed Storage / Domain Pool** | Attaching per-family component/world data (`StaticMesh`, `Light`, `RigidBody`) with `O(1)` slot lookup and zero coordinator coupling | [ADR-0035](Decisions/0035-horizontal-component-domains-and-world-storages.md) |
| **Immutable Descriptor / Snapshot** | Crossing module or thread boundaries safely (`RenderScene`, `InputSnapshot`, `EngineRuntimeConfig`) | [RULES.md](RULES.md) Principle V |
| **Narrow Interface + Capability Query (ISP)** | Keeping user-facing contracts clean while opting into advanced host features (`IRenderBackend`, `IGameInstance`) | [ADR-0031](Decisions/0031-scene-resource-render-backend-and-filament.md), [ADR-0036](Decisions/0036-runtime-subsystem-registry-and-narrow-game-contracts.md) |
| **Fixed-Capacity Registry + Composition Root** | Registering subsystems (`IEngineSubsystem`), domains (`IComponentDomain`), and cookers (`IAssetCookerRegistry`) once at startup | [ADR-0029](Decisions/0029-platform-runtime-module-and-composition-launcher.md), [ADR-0036](Decisions/0036-runtime-subsystem-registry-and-narrow-game-contracts.md) |
| **Private Adapter / Bridge + Boundary Factory** | Isolating Filament, Vulkan, Win32, and Android NDK inside `Private/**` behind a `Public/` contract | [ADR-0019](Decisions/0019-use-private-native-input-adapters.md), [ADR-0031](Decisions/0031-scene-resource-render-backend-and-filament.md) |

### Anti-Patterns to Avoid (App/Enterprise GoF & Patchwork Smells)
- **Patternitis / App-style GoF OOP**: `AbstractFactory`, `Visitor`, `Decorator` chains, per-entity `Observer` event buses, `std::shared_ptr` object graphs, or deep inheritance trees where plain structs, dense pools, and free functions are faster and clearer.
- **Patchwork feature bolting (God Classes & Fat Interfaces)**: appending new concrete-type methods, branches, `friend` declarations, or optional default-stub virtuals onto existing coordinators (`EngineRuntime`, `PlayWorldState`, `PlayComponentDispatcher`, `World`, `IGameInstance`, `GpuContentStore`, `FilamentResourceManager`) instead of using an extension seam.
- **Hidden Singletons / global mutable state**: breaks deterministic teardown, test isolation, and multi-session lifecycle.
- **Artificially micro-shattering linear code**: splitting a clean, cohesive 120-line sequential importer/uploader into 10 tiny scattered functions harms readability and cache locality; split along *responsibility/ownership* boundaries, not arbitrary tiny line counts.
- **Unbounded retry queues or silent drops**: masks leaks and backpressure failures; fail explicitly or apply bounded backpressure.

## 5. Structural Health Signals & Anti-Patchwork Review Rule

`Tests/Architecture/verify-structural-health.ps1` runs in **warning-only mode** inside `Tests/Architecture/verify-architecture.ps1` to surface bloat and coupling early without imposing brittle line-count failures on cohesive engine code:

- **High-priority coupling signals (fix architecture, do not patch around)**:
  - Core coordinators referencing concrete leaf component types (OCP breach).
  - Public `I*` interfaces exceeding **15 virtual methods** (ISP breach).
  - Classes declaring **> 3 `friend`s** (encapsulation/coupling spiderweb).
  - `Public/*.h` headers pulling **> 12 `#include`s** (compile-time fan-out).
- **Advisory size signals (review for SRP, do not artificially shatter cohesive flows)**:
  - Production `.cpp > 1200 LOC`, `.h > 350 LOC`, or single function `> 180 LOC`.
- **Mandatory Blast-Radius Stop Rule**: During planning (before writing code), every [Design Note](../Designs/README.md) must audit blast radius. If adding a new **Component**, **Subsystem**, or **Asset kind** requires mutating more than 2–3 existing core/framework files or adding concrete-type branches to a coordinator, **STOP** — establish or refactor the extension seam via ADR first instead of patching existing files.
