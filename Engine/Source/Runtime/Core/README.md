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

Pure C++17/20 STL-only `JetEngine::Math` (`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`,
`Mat4`, `Transform`) is owned directly by [Math.h](Public/Math.h) with zero external
dependencies (`Mat4` is 64-byte `alignas(16)` column-major, Right-Handed convention).
Diagnostic text is owned and bounded; Events borrows are invalidated by recording or
rotation. Authority: [ADR-0023](../../../../Docs/Architecture/Decisions/0023-bound-diagnostic-retention-and-export.md) and [ADR-0030](../../../../Docs/Architecture/Decisions/0030-engine-owned-core-math-and-right-handed-convention.md).
