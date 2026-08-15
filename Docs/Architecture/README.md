# JetEngine Architecture Documentation

This directory is the authoritative architectural description of JetEngine. The documents describe ownership, dependency direction, runtime concepts, and project conventions before implementation begins.

## Reading order

1. [Architecture Overview](01-architecture-overview.md)
2. [Module Map](02-module-map.md)
3. [Dependency Rules](03-dependency-rules.md)
4. [Runtime Lifecycle](04-runtime-lifecycle.md)
5. [Game Project Layout](05-game-project-layout.md)
6. [Architecture References](06-architecture-references.md)
7. [Implementation Sequencing](07-implementation-sequencing.md)
8. [Core Lifecycle Design](08-core-lifecycle-design.md)
9. [Runtime Layers](09-runtime-layers.md)
10. [Writing Architecture Docs](Guides/writing-architecture-docs.md)
11. [Architecture Decision Records](Decisions/README.md)

## Document authority

When documents disagree, use this priority:

1. Accepted Architecture Decision Records.
2. [Runtime Layers](09-runtime-layers.md) — which layer a responsibility belongs to.
3. Dependency rules and module ownership documents.
4. Module-level `README.md` files.
5. Implementation notes and sequencing documents.

An implementation must not silently override an accepted architectural decision. Update the decision or create a superseding ADR first.

## Templates

- [System Architecture Document](Templates/system-architecture-template.md)
- [Module Architecture Document](Templates/module-architecture-template.md)
- [Architecture Decision Record](Templates/adr-template.md)
- [Game Project README](Templates/game-project-readme-template.md)
