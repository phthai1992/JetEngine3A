# JetEngine — Agent instructions

Scope: repository work. Reviewed: 2026-11-07.

## Rules

- Unreal is a design reference, never a porting target. Borrow layering/vocabulary,
  never UObject, reflection, codegen or GC machinery; see
  [ADR-0008](Docs/Architecture/Decisions/0008-handle-based-entity-core.md).
- Cross-module architecture needs an accepted ADR before implementation/merge.
- The Forge is contained to exact approved boundaries in Constitution II.
- Preserve authored/local work and historical approvals/evidence. Generated output
  stays ignored. Failed, Deferred and Inconclusive results retain their meaning.

## Read by topic

1. Read the [constitution](.specify/memory/constitution.md) and relevant constraints.
2. Use [Docs/README](Docs/README.md) to choose the task topic.
3. Read [runtime layers](Docs/Architecture/09-runtime-layers.md) before placing a
   responsibility, then the owning module README and current contract.
4. Select relevant [accepted ADRs](Docs/Architecture/Decisions/README.md) through
   the index. Do not load all closed plans for a routine coding task.

Ownership/allowed edges: [module map](Docs/Architecture/02-module-map.md) and
[dependency rules](Docs/Architecture/03-dependency-rules.md). Ordering/cleanup:
[lifecycle](Docs/Architecture/04-runtime-lifecycle.md). Builds/tests:
[validation](Docs/Validation/README.md). Shared extraction retains the
[two-implemented-consumer gate](Docs/Architecture/07-implementation-sequencing.md).

## Historical retrieval

Use [specs/README](specs/README.md) for feature scope, closure and follow-ups.
001–013 retain original paths and are excluded from ordinary context search;
future features stay visible. Explicit history search:

```powershell
rg --no-ignore -n --glob '*.md' 'ObjectId' specs/008-object-runtime-core
```

Full governance/source audits use complete tracked/catalog inventories, not search
exclusions. The [historical lifecycle design](Docs/Architecture/08-core-lifecycle-design.md)
is retained for audit; maintained contracts explain current behavior.
