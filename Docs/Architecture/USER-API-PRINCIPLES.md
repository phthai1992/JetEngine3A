# JetEngine User API Design Principles

Scope: Authoring and evolving public gameplay APIs in `GameFramework` and `SceneFramework` ("Simplified Unreal — Deterministic Handle Core").

## 1. Max 1–2 Canonical Ways
Every common gameplay task (loading a level, spawning an entity or model, attaching a camera, reading input) must expose **one canonical primary path** (and at most one explicit advanced path when fine-grained control is required). Never maintain parallel APIs with different vocabularies for the same operation.

## 2. Zero Boilerplate for Built-in Types
Engine-provided components and core services must be registered automatically during runtime/session initialization. `PlayGame::OnConfigure` is reserved strictly for game-specific custom components and project policies, while manual `RegisterComponent<T>` calls remain idempotent.

## 3. 2-Line Scoped Safe Borrowing
Accessing `PlayObject` or `PlayComponent` state through `With` / `WithComponent` must stay concise (2–3 lines for standard mutations) and accept both `void` and `RuntimeResult` callbacks. Ergonomics must never weaken handle validation, epoch checks, or SafePoint mutation rules.

## 4. Component-First Visuals, Lighting & Cameras
Rendering visuals, lights, and viewpoints flow uniformly through components (`StaticMeshComponent`, `*LightComponent`, `CameraComponent` paired with `PlayWorld::SetActiveCamera`). Avoid duplicating visual or camera convenience methods directly onto `PlayObject` or world coordinators.

## 5. Deterministic Value Helpers Over GC/Latent Graphs
Multi-phase asynchronous workflows (such as level streaming) must expose clear lifecycle hooks on `PlayGame` paired with zero-heap-allocation value-struct trackers (e.g., `PlayLevelHelpers.h`). Do not force game authors to write verbose manual state machines, and never introduce GC or latent-graph runtime overhead.

## Checklist for New User-Facing APIs
- Does this add a second way to do something an existing canonical API already covers? If yes, consolidate instead.
- Can a game author perform the common case in `<= 3` lines without manual registration or heap allocation?
- Does it keep coordinators free of concrete component branches per ADR-0035 and ADR-0040?
