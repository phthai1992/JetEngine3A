# Core

Scope: implemented module contract. Owner: Core. Reviewed: 2026-11-07.

Core owns result/ownership values, build switches and bounded diagnostics. It owns no
scheduling, graphics, asset, host or gameplay policy. The diagnostic sink retains 4096
ordinary and 1024 critical records, <=256 bytes each and <=2 MiB total; host owns
IO/export.

Ordinary overflow drops oldest/counts; critical overflow makes evidence Inconclusive.
Math uses radians, column vectors, translation * rotation * scale and parentWorld *
childLocal. Explicitly initialize SIMD values; no portable sizeof/alignment/packing
guarantee.

Persist scalar fields, compare with epsilon 1e-5f.

Detailed behavior: [maintained contract](../../../../Docs/Architecture/Contracts/errors-and-numerics.md).

## Module ownership

Core owns generic results, build flags, the exact math gateway and bounded diagnostics; scheduling, frame lifetime and assets stay outside Core.

## Module contract

The owning [contract source](Public/RuntimeDiagnostic.h) defines the callable surface and lifetime.

## Module errors

Critical loss, critical truncation and export failure make an interval Inconclusive. RuntimeResult severity belongs to the operation, not the diagnostic message text.

## Module compatibility

The eight math aliases and EO1 numeric values stay unchanged. Diagnostic text is now
owned and bounded; Events borrows are invalidated by recording or rotation. Authority:
[accepted decision](../../../../Docs/Architecture/Decisions/0023-bound-diagnostic-retention-and-export.md).

The exact `Engine/Source/Runtime/Core/Public/Math.h` gateway includes only
`Common_3/Utilities/Math/MathTypes.h` and exposes `JetEngine::Math` aliases
`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `MatrixTransform` and
`Transform`. Graphics, renderer, resource, command, swapchain, window,
Android-native and application-host types remain forbidden from general public
contracts. This is an alias-only exception, not a directory-wide Forge allowance.
