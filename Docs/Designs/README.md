# JetEngine Feature Design Notes

Lightweight 1–2 page design notes for normal features (single-module work or multi-file features that preserve existing architecture boundaries). Replaces heavy Spec Kit directories.

- **When to write a Design Note**: any non-trivial feature or subsystem extension before coding. Follow [DESIGN-GUIDELINES.md](../Architecture/DESIGN-GUIDELINES.md) (Boundaries -> Memory Safety -> Performance -> Selective SOLID -> Engine Patterns).
- **When to write an ADR instead**: adding/removing/reversing a module dependency, moving ownership across modules, changing a public lifecycle/threading/persistent format, introducing a new module, or adding/refactoring a cross-module extension seam -> add a 1-page ADR in [Docs/Architecture/Decisions](../Architecture/Decisions/README.md).
- **Blast-Radius Stop Rule**: if adding a new Component, Runtime Subsystem, or Asset kind requires editing >2–3 existing core/framework files or adding concrete-type branches to a coordinator (`PlayWorldState`, `PlayComponentDispatcher`, `World`, `EngineRuntime`, `IGameInstance`, `GpuContentStore`, `FilamentResourceManager`), STOP and propose/refactor the extension seam via ADR before implementing the feature.
- **After shipping**: update [CAPABILITY-MAP.md](../Architecture/CAPABILITY-MAP.md) (3–5 lines) and delete or mark the Design Note `[Shipped]`.

## Design Note Template

Copy into `Docs/Designs/<short-slug>.md`:

```markdown
# Design Note: <Feature Name>

- **Status**: Draft | Active | Shipped
- **Date**: YYYY-MM-DD
- **Owning Module(s) & Layer**: e.g. `Renderer` (L3), `FilamentBackend` (L3)
- **Related ADRs / Contracts**: e.g. ADR-0031, `Docs/Architecture/Contracts/rendering.md`

## 1. Goal & Non-Goals
<2-4 concise bullets stating what is delivered and explicitly out of scope.>

## 2. Layer & Ownership
<Which module owns state, borrows, and shutdown order. Confirm zero new forbidden edges in `Scripts/Build/JetEngineModules.psd1`.>

## 3. Extension Seam & Blast-Radius Audit (Anti-Patchwork Gate)
- **Extension Axis**: Component Domain (`ADR-0035`) | Runtime Subsystem (`ADR-0036`) | Asset/GPU Pool (`ADR-0037`) | Internal Feature
- **New files created**: <list>
- **Existing core/framework files modified**: <explicit list + why each touch is strictly necessary>
- **Coordinator Coupling Check**: Confirm zero concrete leaf-type branches, `friend` fan-out (`<= 3`), or Fat Interface hooks (`I* <= 15` virtuals) added to coordinators. If >2-3 existing core/framework files must be mutated to add a new Component/Subsystem/Asset kind, stop and design the missing extension seam first.

## 4. Public API & Format Changes
<Exact header types/methods or cooked/authored schema changes.>

## 5. Memory, Threading & GPU Budget Impact
<Fixed capacities, pool/fence lifetimes, main-thread vs worker affinity, hot-path zero-alloc/zero-virtual confirmation, and impact on `Docs/Validation/resource-budgets.md`.>

## 6. Verification Plan
<Unit tests, contract/boundary tests, `verify-architecture.ps1` structural warning check, and Windows/Android smoke checks required before merge.>
```
