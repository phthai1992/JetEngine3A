# JetEngine Design & Planning Guidelines

Practical engineering guidance for planning features, authoring [Design Notes](../Designs/README.md), and reviewing C++ changes.
Subordinate to [RULES.md](RULES.md) (Constitution 5.0.0) and accepted [ADRs](Decisions/README.md): never override a rule, ADR, or resource ceiling for convenience.

## Priority Order (Strict)

When trade-offs arise during planning or design, higher-priority principles ALWAYS win over lower ones:

1. **Architecture Boundaries & Invariants** — obey module DAG (`L7 -> L0` in `Scripts/Build/JetEngineModules.psd1`), `Public/` vs `Private/` containment (`FilamentBackend/Private/**`, `Platform/Private/**`), and pure C++ STL-only `Core`.
2. **Memory Safety, Ownership & Bounded Resources** — prevent leaks, use-after-free, and unbounded growth before optimizing anything else.
3. **Performance & Hot-Path Discipline** — keep per-frame and worker paths allocation-free, cache-friendly, and free of avoidable stalls.
4. **Selective C++ SOLID** — apply SRP, narrow ISP interfaces, DIP across module boundaries, and composition over inheritance without turning hot paths into virtual OOP graphs.
5. **Engine-Idiomatic Patterns Only** — introduce a pattern only when a concrete isolation boundary or extension point requires it; otherwise prefer plain structs and free functions.

---

## 1. Memory Safety & Leak Prevention Checklist

- **Single clear owner**: every heap allocation, handle pool, native OS/GPU resource, and worker thread has one explicit owner and deterministic teardown order.
- **RAII & no reference cycles**: prefer `std::unique_ptr`, value semantics, or generational handles over `std::shared_ptr`. Never create cyclic ownership across subsystems.
- **Explicit borrow invalidation**: raw pointers, views, and spans passed across boundaries must document lifetime and invalidation rules ([RULES.md](RULES.md) Principle V).
- **Atomic failure rollback**: multi-step initialization or resource admission must release all partial allocations on failure (zero partial admission, no leaked handles/counters).
- **Async & GPU retirement**: never free buffers while a worker thread or GPU frame still references them; release only after worker cancellation acknowledgement or GPU fence completion.
- **Bounded everything**: every queue, cache, pool, and demand list has an explicit cap aligned with [resource-budgets.md](../Validation/resource-budgets.md); return typed errors (e.g. `CapacityExceeded`) rather than silently growing unboundedly.

## 2. Performance & Hot-Path Checklist

- **Zero per-frame heap churn**: avoid `new`/`delete`, transient `std::vector` growth, or `std::string` allocations in per-frame update/render loops; pre-allocate pools or reuse scratch buffers.
- **Data locality & compact layouts**: store hot-path entities/components/render items in contiguous arrays indexed by compact handles; keep record structs compact and aligned (see ceilings in [resource-budgets.md](../Validation/resource-budgets.md)).
- **Minimize indirection in hot paths**: avoid per-item `virtual` dispatch, `std::function` captures, or deep pointer chasing inside inner loops. Reserve virtual interfaces for coarse module/service boundaries.
- **No main-thread blocking or GPU stalls**: keep file/decode I/O off the main thread; apply backpressure instead of steady-state whole-device `WaitIdle` or lock contention.
- **Measure before tuning**: optimize based on profiler/budget evidence; performance work never excuses breaking admission caps or ownership contracts.

## 3. Selective C++ SOLID

- **SRP**: separate data representation from policy, simulation (`World`/`EngineRuntime`) from rendering (`RenderCore`/`FilamentBackend`), and authoring tools from shipping runtime.
- **ISP**: prefer narrow, consumer-focused interfaces over monolithic "God interfaces" (e.g., [ADR-0031](Decisions/0031-scene-resource-render-backend-and-filament.md) splitting `IRenderDevice`, `IRenderResourceService`, `ISceneSubmitter`, and `IRenderDiagnostics`).
- **DIP**: higher layers depend on `Public/` contracts, immutable descriptors, or handles; concrete backend/OS implementations stay in `Private/` and are wired at the Composition Root (`Launcher`).
- **OCP via Composition**: extend behavior via handles, components ([ADR-0027](Decisions/0027-extensible-playobject-components.md)), or new modules rather than mutating `Core` or building deep inheritance hierarchies.

## 4. Preferred Engine Patterns vs. Anti-Patterns

| Prefer (when justified) | Use For | Reference |
| --- | --- | --- |
| **Handle / Generational Pool** | Entity, asset, and GPU resource identity without GC or dangling pointers | [ADR-0008](Decisions/0008-handle-based-entity-core.md) |
| **Immutable Descriptor / Snapshot** | Crossing module or thread boundaries safely (`RenderScene`, `InputSnapshot`) | [RULES.md](RULES.md) Principle V |
| **Narrow Interface + Facade** | Segregating consumer dependencies while exposing one clean entry point | [ADR-0031](Decisions/0031-scene-resource-render-backend-and-filament.md), [ADR-0026](Decisions/0026-level-centric-management.md) |
| **Private Adapter / Bridge** | Isolating Filament, Vulkan, Win32, and Android NDK inside `Private/**` | [ADR-0019](Decisions/0019-use-private-native-input-adapters.md), [ADR-0030](Decisions/0030-engine-owned-core-math-and-right-handed-convention.md) |
| **Boundary Factory** | Constructing private implementations behind a `Public/` contract | `CreateFilamentRenderBackend` |
| **Composition Root** | Centralizing wiring of concrete platform/backend/session dependencies | `Launcher` ([ADR-0029](Decisions/0029-platform-runtime-module-and-composition-launcher.md)) |

### Anti-Patterns to Avoid
- **Patternitis / speculative GoF OOP**: adding `AbstractFactory`, `Visitor`, `Observer`, or deep inheritance when a plain `struct` + free function solves the problem cleanly.
- **Hidden Singletons / global mutable state**: breaks deterministic teardown, test isolation, and multi-session lifecycle.
- **God interfaces & leaky abstractions**: exposing backend/OS types or forcing consumers to depend on unrelated methods.
- **Unbounded retry queues or silent drops**: masks leaks and backpressure failures; fail explicitly or apply bounded backpressure.
