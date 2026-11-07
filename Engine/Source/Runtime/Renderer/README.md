# Renderer

Scope: implemented module contract. Owner: Renderer. Reviewed: 2026-11-07.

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

## Accepted component producer target (implementation pending)

[ADR-0027](../../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
adds future L6 mesh/camera producers, preserving submission/retirement interfaces.
Renderer consumes immutable technical packets, never components or Level pointers.
The first adapter is whole-mesh/single-material; sections/material slots remain
outside scope. Camera choice/empty-view policy stays above Renderer. Existing
fence/pin evidence cannot certify future components.
