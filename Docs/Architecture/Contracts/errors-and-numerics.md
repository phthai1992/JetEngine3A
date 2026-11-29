# Errors and numerical validity

Scope: returned failures and numerical admission. Owner: Core and contract owners.
Reviewed: 2026-11-07. Authority: ADR-0018 and retained per-module decisions in the [index](../Decisions/README.md).

[RuntimeResult](../../../Engine/Source/Runtime/Core/Public/RuntimeResult.h) carries
code and explicit severity. The operation chooses Recoverable or Fatal according
to whether session invariants survive. Runtime returns errors to its host; it
does not secretly perform shutdown inside Initialize/Tick/RenderFrame. Use
non-result outputs only after success and preserve specified unchanged outputs on
rejection. Local content failure and release safety are separate facts.

InvalidArgument covers malformed/foreign data; InvalidTransition disallows an
operation at the current stage; Cancelled denotes expired scope/capture; wrong
thread reports ThreadViolation; exhausted bounded admission is CapacityExceeded;
unsupported mode/version is Unsupported; corrupt semantic data is DataInvalid.
An accepted queued request is not completed activation or safe release.

NV1 rejects nonfinite or negative delta before frame-state mutation; zero is valid.
SetTimeDilation rejects nonfinite values and clamps finite negative dilation to zero.
Validate raw and scaled delta, including multiplication overflow, before input,
transition or counter mutation; pause does not excuse invalid raw delta.
Placement needs finite components and valid unit quaternion. View construction
requires a valid projection and invertible selected placement. Return a checked
error and skip an invalid view rather than substitute identity. Math values must
be explicitly initialized: pinned SIMD default constructors need not initialize
storage. Do not assume Vec3 is 12 bytes. Compare convention results with the
documented epsilon (`1e-5f` in the Core convention tests).

Perspective requires `0 < verticalFov < pi`, positive aspect and `0 < near < far`.
Use scale-aware inversion checks; valid non-uniform scale remains supported. Zero
scale on ordinary entities is legal; only a viewpoint needing inversion rejects.

Bounds/count/allocation arithmetic is checked before multiplication, indexing or
allocation. Domain/generation/epoch exhaustion retires values rather than wrapping.
Deferred, Inconclusive, failed and unsupported verification outcomes remain distinct
from Passed. See [BUILD.md](../../Build/BUILD.md) and [RULES.md](../RULES.md).
