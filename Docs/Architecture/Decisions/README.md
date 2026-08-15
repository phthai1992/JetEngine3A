# Architecture Decision Records

Architecture Decision Records capture choices that materially affect module boundaries, dependencies, lifecycle, persistent formats, or long-term maintainability.

## Index

| ADR | Status | Decision |
|---|---|---|
| [0001](0001-separate-engine-framework-and-projects.md) | Accepted | Separate Engine, Framework, and game Projects |
| [0002](0002-isolate-the-forge-behind-a-backend.md) | Accepted; partially superseded by 0004 and 0006 | Isolate The Forge behind ForgeBackend |
| [0003](0003-document-architecture-before-implementation.md) | Accepted | Establish architecture documentation before implementation |
| [0004](0004-use-foundation-application-host.md) | Accepted; partially superseded by 0006 | Use The Forge application host at a private Launcher boundary |
| [0005](0005-foundation-android-host.md) | Accepted; partially superseded by 0006 | Reuse the foundation Android host with late-bound presentation surfaces |
| [0006](0006-public-forge-math-gateway.md) | Accepted | Expose pinned Forge math through one Core gateway |
| [0007](0007-engine-owned-world-lifetime.md) | Accepted | Move the World container into engine ownership |
| [0008](0008-handle-based-entity-core.md) | Accepted; partially superseded by 0009 | Adopt a handle-based entity core in the Engine World, reserving Actor semantics for Framework |
| [0009](0009-render-scene-boundary.md) | Accepted | Add the RenderCore and Renderer modules and cross the render boundary with an immutable scene snapshot |
| [0010](0010-depth-buffer-reverse-z.md) | Accepted | Give the render surface a device-owned depth buffer and adopt reverse-Z as the engine's one depth convention |

ADR-0009 supersedes exactly one clause of ADR-0008 — the sentence naming a
camera record as the second built-in. ADR-0008's entity core, vocabulary rule,
deferred-release destruction model, and two-consumer condition on a generic
component system all remain authoritative.

ADR-0006 supersedes only the absolute public-Forge-type clauses in ADR-0002,
ADR-0004, and ADR-0005. Their graphics translation, application-host, Android,
lifecycle, ownership, and non-math containment decisions remain authoritative.

The active exception is the exact
`Engine/Source/Runtime/Core/Public/Math.h` gateway including only
`Common_3/Utilities/Math/MathTypes.h` and exposing `Vec2`, `Vec3`, `Vec4`,
`Quaternion`, `Mat3`, `Mat4`, `MatrixTransform`, and `Transform` under
`JetEngine::Math`. Graphics, renderer, resource, command, swapchain, window,
Android-native, application-host, and all other non-math Forge types remain
forbidden from general public contracts.

## Numbering

Use the next unused four-digit number. ADR numbers are never reused, even if a decision is superseded.

## Lifecycle

1. Copy `../Templates/adr-template.md`.
2. Set status to `Proposed`.
3. Review affected owners and alternatives.
4. Change status to `Accepted` when the decision is approved.
5. If the choice changes, create a new ADR and mark the old ADR `Superseded`.

Accepted ADR text is historical. Correct spelling or links in place, but record a new ADR for a semantic change.
