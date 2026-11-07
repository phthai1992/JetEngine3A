# PhysicsCore

Scope: directory responsibility. Owner: repository maintainer. Reviewed: 2026-11-07.

- Status: planned
- Layer: Engine
- Owns: low-level physics-world, body, shape, query, and backend contracts
- Allowed dependencies: `Core`
- Forbidden dependencies: character behavior, damage rules, and project gameplay

Gameplay collision components and character movement belong in Framework.
