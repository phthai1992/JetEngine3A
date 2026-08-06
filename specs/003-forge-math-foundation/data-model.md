# Data Model: Forge Math Foundation

This feature introduces no runtime database or persistent object store. Its data
model describes the public type surface, architecture policy, conventions, and
validation evidence that later engine systems consume.

## Foundation Revision

Represents the exact upstream math implementation accepted by JetEngine.

| Field | Meaning |
|---|---|
| Commit | Pinned The Forge commit identifier |
| Public header | Approved foundation math entry header |
| Windows mode | Expected optimized implementation selected on x64 |
| Android mode | Expected optimized implementation selected on ARM64 |

Validation rules:

- The commit must match both authored platform manifests and the checked-out
  submodule.
- A commit change moves validation state to `RevalidationRequired`.
- No authored change may be made inside the submodule for this feature.

## Approved Math Alias

Represents one supported JetEngine-facing name and its type-identical foundation
type.

| Field | Meaning |
|---|---|
| Public name | Name under `JetEngine::Math` |
| Foundation name | Underlying global name from the pinned math header |
| Category | Vector, quaternion, matrix, matrix transform, or decomposed transform |
| Initialization rule | Explicit scalar construction or identity operation |
| Persistence rule | Scalar-field encoding only; raw memory is not stable |

The feature defines exactly eight records: `Vec2`, `Vec3`, `Vec4`,
`Quaternion`, `Mat3`, `Mat4`, `MatrixTransform`, and `Transform`.

Validation rules:

- Every public alias must be type-identical to its mapped foundation type.
- No alias may introduce data members, ownership, allocation, or conversion.
- Types not present in the eight-record allowlist are unsupported even if the
  transitive upstream header makes them visible to the compiler.

## Public Math Gateway

Represents the sole public boundary through which consumers obtain approved math
aliases.

| Field | Meaning |
|---|---|
| Owner | Core |
| Location | Exact public gateway file |
| Foundation include | Exact permitted upstream header |
| Alias set | The eight Approved Math Alias records |
| Consumers | Engine, Framework, Projects, programs, and tests |

Relationships:

- References one Foundation Revision.
- Owns the supported Alias set.
- Is authorized by one accepted Architecture Decision.
- Is the only public-file exception in the Foundation Boundary Policy.

## Math Convention Profile

Represents the shared semantic rules for later transform and rendering work.

| Field | Value |
|---|---|
| Angle unit | Radians |
| Vector multiplication | Column vector, `matrix * vector` |
| Matrix storage interpretation | Columns |
| TRS order | `translation * rotation * scale` |
| Hierarchy order | `parentWorld * childLocal` |
| Test comparison | Per-scalar absolute epsilon `1e-5f` |
| Default initialization | Never assumed |
| Inverse domain | Well-conditioned, non-singular transforms |

Validation rules:

- All six convention cases must use this one profile.
- Documentation, contracts, and tests must not define a conflicting order or
  unit.
- A tolerance change requires documentation and evidence from both platforms.

## Foundation Boundary Policy

Represents the finite include and symbol allowlist.

| Boundary | Permission |
|---|---|
| Core public math gateway | May include only the approved math header and expose only approved aliases |
| ForgeBackend private tree | May use Forge graphics implementation types |
| FoundationHost private tree | May use Forge application-host types |
| Every other source/public contract | Must not directly include a Forge header; consumes the math gateway only |

Validation rules:

- Matching is performed against canonical full paths.
- A directory allowance must not be inferred from the single gateway-file
  exception.
- Non-math graphics, resource, application, OS/platform, and Android-native
  symbols remain forbidden from public contracts.
- Future foundation adapters require a separate accepted ADR.

## Validation Case

Represents one reproducible proof of the contract.

| Field | Meaning |
|---|---|
| Case name | One of identity, translation, quaternion rotation, TRS, inverse, parent-child, alias identity, or boundary fixture |
| Input | Explicit bounded scalar values |
| Expected result | One shared scalar table used by both platforms or a pass/fail boundary outcome |
| Tolerance | `1e-5f` for calculated floating-point values; exact for type/boundary outcomes |
| Platform | Windows/SSE, Android/NEON, or architecture-only |
| Evidence | Process exit code and named test output |

Relationships:

- Uses one Math Convention Profile.
- Exercises one or more Approved Math Alias records.
- Records evidence against one Foundation Revision.

## Governance State

```text
BlockedByCurrentConstitution
  -> ADRProposed
  -> ConstitutionAmendmentProposed
  -> AffectedOwnerApprovalRecorded
  -> ADRAcceptedAndConstitutionAuthoritative
  -> ArchitectureDocumentsSynchronized
  -> GatewayImplementationAllowed
  -> Validated
```

Any foundation revision change moves `Validated` to `RevalidationRequired`.
Dependent gateway implementation must not enter
`AffectedOwnerApprovalRecorded` until both the proposed ADR and complete proposed
constitution diff exist. It must not enter `GatewayImplementationAllowed` until
ADR-0006 records affected-owner approval and is accepted, constitution 3.0.0 is
authoritative, and affected architecture documents are synchronized and pass the
repeatable governance audit.
