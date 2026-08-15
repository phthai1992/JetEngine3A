# JetEngine — Agent Instructions

## Rules

- Unreal Engine is a design **reference**, never a porting target — borrow
  layering/vocabulary, never its machinery (UObject, reflection, codegen,
  GC). See [ADR-0008](Docs/Architecture/Decisions/0008-handle-based-entity-core.md)
  and [Architecture References](Docs/Architecture/06-architecture-references.md).
- Cross-module architecture changes require an accepted ADR before
  implementation merges. See
  [Constitution](.specify/memory/constitution.md) principle IV and
  [Decisions](Docs/Architecture/Decisions/README.md).
- The Forge is contained to specific boundaries only. See Constitution
  principle II.

## Docs map

- [.specify/memory/constitution.md](.specify/memory/constitution.md) — governing principles and quality gates.
- [Docs/Architecture/Decisions/](Docs/Architecture/Decisions/README.md) — accepted ADRs (binding decisions).
- [Docs/Architecture/01-architecture-overview.md](Docs/Architecture/01-architecture-overview.md) — module layout.
- [Docs/Architecture/02-module-map.md](Docs/Architecture/02-module-map.md) — module ownership.
- [Docs/Architecture/03-dependency-rules.md](Docs/Architecture/03-dependency-rules.md) — allowed dependency directions.
- [Docs/Architecture/04-runtime-lifecycle.md](Docs/Architecture/04-runtime-lifecycle.md) — engine/session/world lifecycle.
- [Docs/Architecture/06-architecture-references.md](Docs/Architecture/06-architecture-references.md) — external engines consulted, and how.
- [Docs/Architecture/07-implementation-sequencing.md](Docs/Architecture/07-implementation-sequencing.md) — sequencing rules; per-feature plans live in `specs/`.
- [Docs/Architecture/08-core-lifecycle-design.md](Docs/Architecture/08-core-lifecycle-design.md) — lifecycle design detail.
- [Docs/Architecture/09-runtime-layers.md](Docs/Architecture/09-runtime-layers.md) — **which layer a responsibility belongs to; read before placing anything new.**
