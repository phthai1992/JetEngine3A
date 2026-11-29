# RenderCore

Scope: implemented module contract. Owner: RenderCore. Reviewed: 2026-11-12.

RenderCore supplies technical scene/builder/view values and typed mesh/material GPU
residency over Asset/RenderBackend. It receives no World pointer or gameplay graph.
Qualified content observations distinguish CPU readiness, uploading, resident and
compatible display eligibility.

Scoped claims and exact generation-qualified packet pins keep resources alive until real
consumers/fences drain. Gameplay vocabulary is forbidden here.

Detailed behavior: [maintained contract](../../../../Docs/Architecture/Contracts/rendering.md).

## Module ownership

RenderCore owns value render data, view mathematics and GPU residency pins independent of a World pointer.

## Module contract

The owning [contract source](Public/GpuContentStore.h) defines the callable surface and lifetime.

## Module errors

Invalid/singular views reject under NV1. Unsupported uploads, capacity pressure and epoch mismatch are explicit results; loading does not imply residency.

## Module compatibility

InitializeLifetime creates a technical Asset scope held by residency pins. It is
separate from a closing game World scope and must drain before Asset/device destruction.
Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0022-publish-bounded-frame-packets-with-leases.md).

## Component adapter boundary

[ADR-0027](../../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
leaves this technical boundary unchanged. L6 presentation adapters produce existing
extracted values and Entity/lens selections; no component/Level pointer enters
RenderCore. Shared tuples use existing claims/pins/budgets. Gameplay Ready never
implies GPU/display readiness. GameFramework adapters now use these existing
contracts; the [validation guide](../../../../Docs/Validation/README.md)
separates native/synthetic observations from production/device acceptance.

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented in [RenderContent](Public/RenderContent.h) (`RenderSelectionId` `16 B`, `RenderContent` `48 B`, `RenderItem` `144 B`) and [GpuContentStore](Public/GpuContentStore.h).**

Generalizes resident render selections to `64` complete immutable entries, sharing each resident mesh vertex/index buffer and distinct used material once, separating desired logical selections from resident tuples/claims/pins, and reporting qualified hold reasons and unused-slot zero-residency invariants.

Authority: [ADR-0028](../../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Scoped evidence: [layout accounting](../../../../specs/015-mesh-model-composition/evidence/layout-accounting.md) and [traceability](../../../../specs/015-mesh-model-composition/evidence/traceability.md).
