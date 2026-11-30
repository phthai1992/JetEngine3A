# JetEngine Feature Design Notes

Lightweight 1–2 page design notes for normal features (single-module work or multi-file features that preserve existing architecture boundaries). Replaces heavy Spec Kit directories.

- **When to write a Design Note**: any non-trivial feature or subsystem extension before coding. Follow [DESIGN-GUIDELINES.md](../Architecture/DESIGN-GUIDELINES.md) (Boundaries -> Memory Safety -> Performance -> Selective SOLID -> Engine Patterns).
- **When to write an ADR instead**: adding/removing/reversing a module dependency, moving ownership across modules, changing a public lifecycle/threading/persistent format, or introducing a new module -> add a 1-page ADR in [Docs/Architecture/Decisions](../Architecture/Decisions/README.md).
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

## 3. Public API & Format Changes
<Exact header types/methods or cooked/authored schema changes.>

## 4. Memory, Threading & GPU Budget Impact
<Fixed capacities, pool/fence lifetimes, main-thread vs worker affinity, and impact on `Docs/Validation/resource-budgets.md`.>

## 5. Verification Plan
<Unit tests, contract/boundary tests, and Windows/Android smoke checks required before merge.>
```
