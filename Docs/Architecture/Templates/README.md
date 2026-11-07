# Architecture Document Templates

Scope: authored documentation templates. Owner: repository maintainer. Reviewed: 2026-11-07.

Choose the smallest template that captures the decision or boundary:

- `system-architecture-template.md` for a subsystem spanning multiple modules.
- `module-architecture-template.md` for one module's ownership and lifecycle.
- `adr-template.md` for a specific decision and trade-offs.
- `game-project-readme-template.md` for an individual project's contract and conventions.

Copy a template; do not edit the template itself to document a real system. Remove sections only when they are genuinely not applicable, and state why for safety, lifecycle, threading, or failure-handling sections.
