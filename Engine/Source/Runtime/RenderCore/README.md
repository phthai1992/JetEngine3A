# RenderCore

Scope: implemented module contract. Owner: RenderCore. Reviewed: 2026-11-12.

RenderCore supplies technical scene/builder/view values and typed mesh/material GPU
residency over Asset/GraphicsRHI. It receives no World pointer or gameplay graph.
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

## Accepted mesh/model target (ADR-0028)

**Accepted target on 2026-11-12; implementation and verification pending.**

The successor generalizes resident tuples to64 complete immutable selections, retaining shared geometry and each distinct used material once. Desired logical state, resident entries, scope claims and packet pins are separate bounds. Shared slot/section metadata must fit the existing guard; new metadata/layout/native proof remains pending.

Authority: [ADR-0028](../../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Detailed [Feature 015 contracts](../../../../specs/015-mesh-model-composition/contracts/README.md) and [implementation plan](../../../../specs/015-mesh-model-composition/plan.md) define the new target and remaining gates.
