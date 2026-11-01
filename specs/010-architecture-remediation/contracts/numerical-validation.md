# Numerical validation profile NV1

Status: implementation clarification of accepted ADR0018 under the user's follow-up request to resolve analysis A2. This specifies the oracle before T027; it changes neither SIMD aliases nor the reverse-Z convention.

## Time

Raw delta and dilation must be finite. Finite negative dilation clamps to zero, preserving existing behavior. Compute effective scaled delta before input commitment, transitions, time or counters mutate; reject a non-finite product as InvalidArgument. Paused scaled delta is zero, but invalid raw delta remains rejected. Rejected setter/Tick preserves all previously committed values. No arbitrary finite-delta clamp is added.

## Checked affine view

Inputs are float32 matrix values from the approved math gateway. Require every element finite and an affine bottom row within absolute 1e-6 of `(0,0,0,1)`. Let A be the 3x3 linear part. The canonical oracle computes its inverse and infinity norms in binary64 with pivoting. A singular A fails. Define `rcond = 1 / (normInf(A) * normInf(inverse(A)))`; accept only finite `rcond > 64 * epsilon(float32)`, where epsilon is exactly `2^-23` and the threshold is exactly `2^-17`.

Condition testing excludes translation, so a large translation does not alone make an otherwise usable linear transform singular. Form inverse translation `-inverse(A) * t`, narrow the resulting affine inverse to float32 and reject any non-finite result. The published result must satisfy the fixed expected/reference tolerances below. Implementation may use an equivalent checked algorithm, but classification on the canonical cases must match this oracle; it cannot select an unrelated determinant epsilon.

## Projection

Require finite `0 < verticalFov < pi`, positive aspect, and `0 < near < far`. Compare to binary64 pi `3.14159265358979323846264338327950288`; the float32 value rounded above pi is rejected. Any non-finite final projection element is rejected. Avoid intermediate overflow where valid finite output can be computed. Infinite-far projection is not introduced. Output remains untouched on failure and uses InvalidArgument; EngineRuntime records/skips the invalid view rather than sending non-finite matrices to GPU.

## Canonical cases and tolerance

| Case | Expected result |
|---|---|
| Identity, translation, valid rotation/non-uniform scale `(2,3,0.5)` | Success |
| Uniform linear scale `2^-20` or `2^20`, finite inverse translation | Success; scale alone does not imply ill-conditioning |
| Linear diagonal `(1,1,2^-16)` | Success, rcond above threshold |
| Linear diagonal `(1,1,2^-17)` | Failure at exact boundary |
| Linear diagonal `(1,1,2^-18)` or `(0,1,1)` | Failure |
| Any NaN/Infinity, non-affine bottom row beyond tolerance, non-finite narrowed inverse | Failure, unchanged output |
| Near zero/negative, near equal/above far, FOV zero/negative/at-or-above pi, non-positive aspect | Failure, unchanged output |
| Valid ordinary projection at near and far | Existing reverse-Z depth1 and depth0 expectations |
| Invalid setter, scaled overflow, paused input with invalid raw delta | Failure and no frame-state mutation |

Compare successful float32 matrix elements to the binary64 reference narrowed to float32 using `abs(actual-expected) <= 1e-6 + 2e-5*abs(expected)`. Existing convention cases retain any stricter published 1e-5 checks. Test both sides of the rcond boundary using exact powers of two; do not use platform-dependent random near-boundary cases as the acceptance oracle. CPU agreement is tolerance-based, not a promise of bitwise determinism. Run identical named cases in all applicable configurations on x64 and physical native ARM64.
