# Architecture Decision Records

Architecture Decision Records capture choices that materially affect module boundaries, dependencies, lifecycle, persistent formats, or long-term maintainability.

## Index

| ADR | Status | Decision |
|---|---|---|
| [0001](0001-separate-engine-framework-and-projects.md) | Accepted | Separate Engine, Framework, and game Projects |
| [0002](0002-isolate-the-forge-behind-a-backend.md) | Accepted | Isolate The Forge behind ForgeBackend |
| [0003](0003-document-architecture-before-implementation.md) | Accepted | Establish architecture documentation before implementation |
| [0004](0004-use-foundation-application-host.md) | Accepted | Use The Forge application host at a private Launcher boundary |
| [0005](0005-foundation-android-host.md) | Accepted | Reuse the foundation Android host with late-bound presentation surfaces |

## Numbering

Use the next unused four-digit number. ADR numbers are never reused, even if a decision is superseded.

## Lifecycle

1. Copy `../Templates/adr-template.md`.
2. Set status to `Proposed`.
3. Review affected owners and alternatives.
4. Change status to `Accepted` when the decision is approved.
5. If the choice changes, create a new ADR and mark the old ADR `Superseded`.

Accepted ADR text is historical. Correct spelling or links in place, but record a new ADR for a semantic change.
