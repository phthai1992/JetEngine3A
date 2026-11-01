# Core

EO1 appends generic Unsupported, Cancelled, NotFound, IoFailure, DataInvalid and
CapacityExceeded results after the original codes. Existing numeric values are
preserved. Operation owners select severity; messages are diagnostic text rather
than a control-flow protocol. Core gains no dependency on assets or graphics.

- Status: implemented foundational contracts; P2 acceptance is tracked in feature010
- Layer: Engine
- Owns: generic results, build flags, bounded diagnostics and the exact public math gateway; no generic job API or persistent-format policy
- Allowed dependencies: standard library; the pinned foundation math header only through `Public/Math.h`; explicitly approved foundational libraries
- Forbidden dependencies: other JetEngine runtime modules, graphics, renderer/resource/command/swapchain APIs, application hosts, windows, Android-native types, assets, Framework, Projects, wrapper math storage, and math conversion layers

Core must remain the lowest JetEngine-owned runtime module.

ADR-0006 authorizes exactly one public foundation exception:
`Engine/Source/Runtime/Core/Public/Math.h` may include only
`Common_3/Utilities/Math/MathTypes.h` and expose exactly
`JetEngine::Math::Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`,
`MatrixTransform`, and `Transform` as same-type aliases. Every consumer includes
that gateway and uses the JetEngine names. No other Core file may directly
include The Forge or `Common_3/**`, and this exception grants no graphics,
platform, host, resource, command, swapchain, window, or Android-native surface.

## Public math gateway

Consumers use the authored runtime include root and include the gateway by its
qualified path so the project header cannot shadow the C runtime `<math.h>`:

```cpp
#include "Core/Public/Math.h"

JetEngine::Math::Vec3 position(0.0f, 0.0f, 0.0f);
JetEngine::Math::Quaternion rotation = JetEngine::Math::Quaternion::identity();
JetEngine::Math::Mat4 world = JetEngine::Math::Mat4::identity();
```

The only supported names are `Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`,
`Mat4`, `MatrixTransform`, and `Transform`. Initialize every value explicitly;
do not depend on default-constructor contents. These are direct aliases to The
Forge math types pinned at commit `7443530ef7e888771f307de74b7872becfd64450`,
not JetEngine storage or conversion wrappers. Raw Forge spellings and all Forge
graphics, renderer, resource, command, swapchain, OS/window, Android-native,
application-host, helper, point, SOA, integer, double-precision, and additional
math types remain unsupported in public contracts. A foundation revision or
surface expansion requires a separately reviewed contract and governance change.

## Accepted target and implementation status

The exact eight math aliases remain unchanged. EO1 plans only generic appended outcome codes, with no Core asset/GPU policy or higher-module dependency; code remains unchanged. NV1 applies in RenderCore and does not replace or wrap the approved math types.

Authority: Constitution4.0.0 and accepted ADR0012–0018; [migration and PC/Android gates](../../../../specs/010-architecture-remediation/plan.md). Source/tests/owning docs must co-land in each contribution; later audits cannot defer the first contract update.

<!-- module-contract-v1 -->
## Module ownership

Core owns generic results, build flags, the exact math gateway and bounded diagnostics; scheduling, frame lifetime and assets stay outside Core.

## Module contract

The owning [contract source](Public/RuntimeDiagnostic.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Critical loss, critical truncation and export failure make an interval Inconclusive. RuntimeResult severity belongs to the operation, not the diagnostic message text.

## Module compatibility

The eight math aliases and EO1 numeric values stay unchanged. Diagnostic text is now owned and bounded; Events borrows are invalidated by recording or rotation. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0023-bound-diagnostic-retention-and-export.md).

## Bounded diagnostics (ADR0023)

DiagnosticRecorder reserves4096 ordinary plus1024 critical fixed-value records.
Each record is at most256 bytes; strings/phase names are copied inline. Core knows
no World/GPU lifecycle names: producers select DiagnosticRetentionClass, with
failures and phase-less records preserved automatically. Ordinary overflow evicts
the oldest ordinary record; critical overflow preserves existing critical records
and marks the interval Inconclusive. Counters saturate; critical truncation also
invalidates acceptance. Events is an owner-thread inspection borrow, invalidated
by recording or rotation. Sequence exhaustion never wraps into a reused identity.

Shipping retains critical records and samples ordinary frames once per120 frame
indices; the development flag now controls verbosity rather than whether critical
storage exists. Clear refuses to discard an interval until AcknowledgeExport names
its complete unchanged summary. Rotation creates a new interval without reusing
sequence IDs. Historical failed/lossy exported summaries remain independent.

DiagnosticExportQueue admits two256 KiB blocks without disk IO or waiting for a
sink. The host drains it separately; failed, throwing or saturated sinks increment
sticky loss counters. Fixed storage including metadata stays below2 MiB. There is
no platform/filesystem dependency or generic task API in Core.
