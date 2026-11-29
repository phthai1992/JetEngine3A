# Rendering contract

Scope: extracted values through actual GPU retirement. Owner: World/EngineRuntime/RenderCore/Renderer/RenderBackend/FilamentBackend.
Reviewed: 2026-11-29. Authority: ADR-0009, 0010, 0015, 0018, 0022, 0030 and 0031 in the [index](../Decisions/README.md).

World owns drawable records and read-only extraction into a RenderCore builder.
EngineRuntime owns phase order, snapshot storage and leased publication. RenderCore
owns technical render data and typed mesh/material residency; Renderer consumes
complete values and submits scenes via `RenderBackend::ISceneSubmitter`. Neither service traverses World
or gameplay. RenderBackend owns engine descriptors and ISP interfaces; FilamentBackend privately translates
them. Viewpoint selection belongs above World.

[ViewProjection](../../../Engine/Source/Runtime/RenderCore/Public)
construction is checked: finite, valid projection and invertible placement are
required. Invalid views skip submission with explicit failure; identity fallback
does not mask errors. Pure C++ `JetEngine::Math` supplies the Right-Handed conventions.
OpenGL NDC `z in [-1, 1]` projections are passed to `FilamentBackend`, which delegates
Vulkan depth-range and Reverse-Z precision to Filament's surface-owned depth buffer;
no API-specific clip quirk leaks into gameplay.

Extraction observes settled transforms from the same Tick. Publication captures
immutable scene values and explicit resource pins, without World/Level pointers or
entity-storage borrows. A logical close does not invalidate an already leased
packet. Bounded slots and leases apply backpressure; no silent population clipping.
Current rendering consumes on the owner thread; no render-thread guarantee is implied.

FrameContext and command lists are borrowed for one render callback and expire on
submit/discard. CPU handle destruction is separate from native allocation release.
Generation-qualified resource/packet pins and actual submission serial/fence
completion govern retirement; surface unload retains resources on failed waits.
Do not free in-use memory, force steady-state WaitIdle or infer completion from time.

Visibility requires published Level, committed group visibility and member drawable
state. Hide/show affects extraction independently of updates, individual flags and
viewpoint selection. CPU Ready is insufficient for display Ready, which also
requires compatible scope/device/surface/pipeline residency. See
[resource limits](../../Validation/resource-budgets.md) and [module contracts](../02-module-map.md).

## Current component adapters

GameFramework StaticMeshComponent writes each part's existing Entity/content
values; legacy root visual is a separate lane. Owner/local visibility combines
without altering child flags. Hidden selections retain the shared 64-tuple
reservation and restore content before drawable. Qualified GetVisualStatus
reuses the owning Level/World scope. No per-component Asset scope or material
slot/shader format is added.

Explicit Ready camera selection translates to the unchanged native Entity/lens
ViewpointDesc. Adding a camera does not select it. Ending/unpublished/invalid
camera targets clear to the empty scene; public candidate/cleanup view changes
reject. Surface reload preserves gameplay identity. The private Host main
startup helper is the sole before-publication camera path; Level-v3 resolves the
explicit owner/key only after component Start and commits with main publication.
See [components](components.md), [GameFramework](../../../Framework/Source/GameFramework/README.md)
and the separate [production observations](../../../specs/014-playobject-components/evidence/production.md).

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented in RenderCore ([RenderContent](../../../Engine/Source/Runtime/RenderCore/Public/RenderContent.h)), EngineRuntime ([EngineRuntime](../../../Engine/Source/Runtime/EngineRuntime/Public/EngineRuntime.h)), and Renderer.**

Extraction keeps one `RenderItem` (`144 B`) per drawable `Entity` with a compact `RenderSelectionId` (`16 B`) inside `RenderContent` (`48 B`) and expands mesh sections below `World` from complete immutable pinned selections. `JETCOOK1` remains an explicit legacy pair (including single-material model nodes); `JETCOOK3` uses a checked technical selection ID; all-zero `None` remains non-drawable. Existing RHI indexed draw ranges submit sections only when the complete mesh and every used slot material are ready, suppressing partial/fallback draws when any slot is `Loading` or `Failed`.

Authority: [ADR-0028](../Decisions/0028-mesh-sections-and-model-composition.md). Scoped evidence: [traceability](../../../specs/015-mesh-model-composition/evidence/traceability.md) and [visual observations](../../../specs/015-mesh-model-composition/evidence/visual-observations.md).
