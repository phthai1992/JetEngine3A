# Renderer

Scope: implemented module contract. Owner: Renderer. Reviewed: 2026-11-12.

Renderer consumes extracted immutable packets, declared shader bindings and technical
content observations. It never traverses World or chooses gameplay viewpoints. Complete
submission is bounded with explicit backpressure, never silent truncation.

Reverse-Z and device/surface compatibility agree with RenderCore/RHI. Gameplay
vocabulary is reserved above the renderer.

Detailed behavior: [maintained contract](../../../../Docs/Architecture/Contracts/rendering.md).

## Module ownership

Renderer owns draw submission from extracted values and declared content/bindings; it never traverses World storage.

## Module contract

The owning [contract source](Public/SceneRenderer.h) defines the callable surface and lifetime.

## Module errors

Stale surface leases reject before recording. Device-epoch mismatch is Cancelled; invalid content is DataInvalid; capacity pressure does not truncate a scene.

## Module compatibility

The two-argument Render call remains source-compatible through an optional residency
pin. Initial publication/consumption stays on the owner thread; no render thread is
enabled. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0022-publish-bounded-frame-packets-with-leases.md).

## Component producer boundary

[ADR-0027](../../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
adds L6 presentation producers, preserving submission/retirement interfaces.
Renderer consumes immutable technical packets, never components or Level pointers.
The first adapter is whole-mesh/single-material; sections/material slots remain
outside scope. View selection and empty-view policy stay above Renderer.
Native fence/pin contracts and observed production results retain separate scope.

## Accepted mesh/model target (ADR-0028)

**Accepted target on 2026-11-12; implementation and verification pending.**

The successor groups by complete selection and issues existing indexed draw ranges only after all required sections/resources/pipelines are ready. A loading/failed slot suppresses its complete component. No gameplay traversal, per-section Entity, new backend API or current source support is implied.

Authority: [ADR-0028](../../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Detailed [Feature 015 contracts](../../../../specs/015-mesh-model-composition/contracts/README.md) and [implementation plan](../../../../specs/015-mesh-model-composition/plan.md) define the new target and remaining gates.
