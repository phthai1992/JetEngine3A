# Contract: Cross-Platform Math Validation

## Common execution contract

- Windows and Android compile the same convention-test source.
- Each process prints a named result for every case and returns nonzero on any
  failure.
- Inputs are explicitly initialized and bounded.
- Both processes use the same expected scalar table. Each calculated scalar is
  compared with its corresponding expected scalar using absolute epsilon
  `1e-5f`; acceptance does not require a separate direct comparison of captured
  Windows and Android outputs.
- Windows validation confirms the SSE mode selected by the pinned foundation.
- Android validation confirms the NEON mode selected by the pinned foundation.

## Required behavior cases

| Case | Input | Expected result |
|---|---|---|
| Identity | Identity matrix applied to homogeneous `(1, 2, 3, 1)` | `(1, 2, 3, 1)` |
| Translation | Translation `(2, -3, 4)` applied to homogeneous `(1, 2, 3, 1)` | `(3, -1, 7, 1)` |
| Quaternion rotation | Positive 90-degree Z rotation applied to direction `(1, 0, 0, 0)` | `(0, 1, 0, 0)` |
| TRS | `T=(10,0,0)`, positive 90-degree Z rotation, `S=(2,3,1)`, applied to `(1,0,0,1)` | `(10, 2, 0, 1)` |
| Inverse | Inverse of a well-conditioned nonzero-scale TRS multiplied by the original matrix | Identity matrix |
| Parent-child | Parent `T=(5,0,0)` plus positive 90-degree Z rotation; child `T=(2,0,0)`; transform origin | `(5, 2, 0, 1)` |

The validation may add an identity check for the decomposed `Transform`, but it
must not read any default-constructed value.

## Alias/public-contract cases

- Each of the eight JetEngine names is type-identical to its documented
  foundation type.
- Each alias can be explicitly initialized and consumed by a corresponding
  inline foundation operation.
- No test asserts a concrete SIMD type size or alignment as public ABI.
- The public-contract consumer compiles without graphics, application-host, or
  project initialization.

## Windows evidence

- Generated Debug, Release, and Automation projects compile the public contract.
- The existing headless test executable runs the convention cases successfully.
- Existing runtime and public-contract suites remain green.

## Android evidence

- Debug and Release native builds compile the gateway and standalone test
  executable for API-31 ARM64.
- The generated `JetEngineCoreMathTests` target contains both shared contract
  sources: `Engine/Tests/TestMain.cpp` and
  `Engine/Source/Runtime/Core/Tests/MathPublicContractCompile.cpp`; the
  convention-test source is added when behavior validation is implemented.
- The test executable is copied to a stable ignored output path.
- A device runner requires an explicitly authorized device serial, then pushes
  the executable and `libc++_shared.so` to a unique
  temporary directory under `/data/local/tmp`, marks the executable runnable,
  executes it with that directory in `LD_LIBRARY_PATH`, captures output and exit
  code, and removes the temporary directory on success or failure.
- Acceptance requires an authorized API-31-or-newer ARM64 device and process exit
  code zero with all named cases passing.

The standalone executable must not be packaged into the Sandbox APK or called by
production application lifecycle code.
