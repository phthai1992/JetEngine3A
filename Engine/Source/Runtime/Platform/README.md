# Platform

Scope: directory responsibility. Owner: repository maintainer. Reviewed: 2026-11-07.

- Status: planned
- Layer: Engine
- Owns: OS, filesystem, time, thread, process, and platform capability abstractions
- Allowed dependencies: `Core`
- Forbidden dependencies: renderer policy, gameplay, and projects

Private platform implementations may delegate to The Forge where appropriate, but public contracts remain JetEngine-owned.
