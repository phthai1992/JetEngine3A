# Implementation Plan: Forge Math Foundation

**Branch**: `003-forge-math-foundation` | **Date**: 2026-08-05 | **Spec**: [spec.md](./spec.md)

**Input**: Feature specification from `/specs/003-forge-math-foundation/spec.md`

## Summary

Expose the pinned The Forge math implementation through one Core-owned public
gateway, `Engine/Source/Runtime/Core/Public/Math.h`, using type aliases rather
than JetEngine-owned storage or conversion wrappers. The gateway supports eight
approved types, fixes the engine-wide transform conventions, and is protected by
exact-file dependency checks plus shared Windows and Android behavioral tests.

This feature intentionally narrows an existing architectural guarantee. ADR-0006,
Constitution 3.0.0, and synchronized authoritative documentation must therefore
land before the public gateway and build changes.

## Technical Context

**Language/Version**: C++17 for runtime/tests; Windows PowerShell 5.1-compatible build and validation scripts

**Primary Dependencies**: The Forge pinned at commit `7443530ef7e888771f307de74b7872becfd64450`; `Common_3/Utilities/Math/MathTypes.h`; existing JetEngine test framework; MSVC v142; Android NDK r21e, CMake, Gradle, and ADB

**Storage**: N/A. Math values are runtime values; raw SIMD memory must not become a save, scene, or network format.

**Testing**: Existing `JET_TEST` registry on Windows; a standalone native Android math-test executable using the same test sources; architecture and cross-document governance PowerShell checks; public-contract compile targets

**Target Platform**: Windows 10/11 x64 and Android API 31+ ARM64

**Project Type**: Native modular game engine with generated Windows and Android build graphs

**Performance Goals**: Alias use introduces no allocation, storage wrapper, runtime conversion, graphics initialization, or additional linked foundation subsystem

**Constraints**: One exact public gateway; one approved foundation header; eight allowlisted aliases; explicit initialization; radians; column-vector convention; each platform compares with one shared expected-scalar table using absolute epsilon `1e-5f`; generated build output remains unedited

**Scale/Scope**: Eight aliases, six deterministic behavior groups, two target platforms, one new ADR, one major constitution revision, and focused generator/test/documentation changes

## Constitution Check

### Pre-design gate

**Status**: PASS for planning; implementation is blocked until the governance
phase completes.

| Principle | Assessment |
|---|---|
| I. Dependencies Flow Toward the Engine | PASS. Core consumes only an approved lower-level foundation; Engine does not depend on Framework or Projects, and no upward dependency is introduced. |
| II. The Forge Is Contained by Approved Private Integration Boundaries | CURRENT CONFLICT. The current 2.0.0 text forbids all public Forge types. ADR-0006 and Constitution 3.0.0 must define the exact math-only gateway exception before code lands while preserving every non-math prohibition. |
| III. Core Remains Foundational | PASS AFTER GOVERNANCE. Core gains only the approved header-only math foundation and remains independent of graphics, windowing, gameplay, assets, other runtime modules, Framework, and Projects. |
| IV. Cross-Module Architecture Requires an ADR | PASS. ADR-0006, affected-owner approval, the constitution amendment, and synchronized architecture documents form the mandatory first implementation phase. |
| V. Public Contracts State Ownership and Lifetime | PASS AFTER GOVERNANCE. The gateway exposes ordinary consumer-owned value aliases with no wrapper storage, borrowed resource, callback, transfer, or new lifetime behavior; revision-coupled source compatibility is documented. |
| VI. Implementation Includes Proportional Verification | PASS. Exact boundary fixtures, compile contracts, shared behavior tests, platform builds, lifecycle/package regression, and same-contribution documentation cover the affected contract and risk. |
| VII. Generated Output Is Never Source | PASS. Only authored manifests and generators are changed; generated projects are regenerated, verified, disposable, and never edited as source. |

The conflict is resolved by ordering, not by waiver: no gateway implementation
may merge while Constitution 2.0.0 remains authoritative.

### Post-design gate

**Status**: PASS with the same mandatory ordering gate.

The design preserves a single exact-file exception, does not expose graphics,
host, Android, or lifecycle foundation types, and adds mechanical checks for
direct `Common_3/**` includes and unsupported math surfaces. The build design
edits only manifests, generators, scripts, tests, and documentation. No
constitution violation requires a complexity exception once ADR-0006 and
Constitution 3.0.0 are accepted.

## Project Structure

### Documentation for this feature

```text
specs/003-forge-math-foundation/
|-- plan.md
|-- research.md
|-- data-model.md
|-- quickstart.md
|-- contracts/
|   |-- forge-math-public-contract.md
|   |-- foundation-boundary-contract.md
|   `-- math-validation-contract.md
|-- checklists/
|   `-- requirements.md
`-- tasks.md                         # created later by $speckit-tasks
```

### Source and authored build files affected

```text
.specify/memory/
`-- constitution.md

Docs/
|-- Architecture/
|   |-- 01-architecture-overview.md
|   |-- 02-module-map.md
|   |-- 03-dependency-rules.md
|   |-- 07-core-engine-roadmap.md
|   `-- Decisions/
|       |-- 0002-isolate-the-forge-behind-a-backend.md
|       |-- 0004-use-foundation-application-host.md
|       |-- 0005-foundation-android-host.md
|       |-- 0006-public-forge-math-gateway.md
|       `-- README.md
`-- Build/
    `-- Android.md

Engine/
|-- Foundation/README.md
|-- Source/Runtime/Core/
|   |-- Public/Math.h
|   |-- Tests/
|   |   |-- ForgeMathConventionTests.cpp
|   |   `-- MathPublicContractCompile.cpp
|   `-- README.md
`-- Source/Runtime/README.md

Framework/
`-- README.md

Scripts/Build/
|-- Windows/
|   |-- JetEngineBuild.psd1
|   `-- GenerateJetEngineSolution.ps1
`-- Android/
    |-- JetEngineAndroidBuild.psd1
    |-- GenerateJetEngineAndroidProject.ps1
    `-- BuildJetEngineAndroid.ps1

Tests/
|-- Architecture/
|   |-- verify-foundation-boundary.ps1
|   |-- verify-forge-math-governance.ps1
|   |-- verify-generated-output.ps1
|   `-- fixtures/foundation-boundary/
|       |-- valid-math-gateway/
|       |-- invalid-direct-math-include/
|       `-- invalid-raw-math-consumer/
|-- Integration/
|   `-- android-core-math.ps1
`-- README.md
```

**Structure Decision**: Keep the feature inside the existing modular engine and
authored generator layout. Core owns the single public header and shared test
sources. Platform build scripts only compile, stage, and execute those shared
sources; they do not create platform-specific math APIs.

## Implementation Strategy

### Phase A - Governance and architecture gate

1. Draft ADR-0006 from `Docs/Architecture/Templates/adr-template.md`, including
   motivation, affected owners, dependency direction/lifetime, considered
   alternatives, consequences, the exact gateway/header/alias allowlist,
   convention profile, verification, migration/removal, revision coupling, and
   partial supersession of only the absolute public-type clauses in ADR-0002,
   ADR-0004, and ADR-0005.
2. Prepare the complete proposed Constitution 3.0.0 diff in
   `.specify/memory/constitution.md`, including Principle II, Principle III,
   review gate 2, the Sync Impact Report, version, Last Amended date, motivation,
   affected principles, compatibility impact, migration plan, and required
   authoritative-architecture updates. The unapproved diff is not authoritative
   and cannot merge at this stage.
3. Present the actual proposed ADR and constitution diff to every affected module
   or product-area owner. Only after recording their approval may ADR-0006 become
   accepted and the drafted `2.0.0` to `3.0.0` amendment become authoritative.
4. Synchronize the architecture overview, module map, dependency rules, Core,
   Foundation, Framework, runtime/test, build, and roadmap documentation.
5. Run the repeatable cross-document governance audit and architecture boundary
   validation before permitting gateway work.

**Exit condition**: ADR-0006 contains recorded affected-owner approval and is
accepted, Constitution 3.0.0 is authoritative, the governance audit passes, and
documentation no longer claims an absolute public-math prohibition.

### Phase B - Public gateway and generated build graph

1. Add `Core/Public/Math.h` with the single `MathTypes.h` include and eight
   aliases under `JetEngine::Math`.
2. Add the foundation include root to only authored target manifests that compile
   the gateway or its consumers.
3. Extend the Windows generator so the shared math test sources enter the
   existing `JetEngineTests` and `SandboxPublicContractCompile` targets.
4. Extend the Android generator with `JetEngineCoreMathTests`, containing the
   shared `Engine/Tests/TestMain.cpp` and
   `Engine/Source/Runtime/Core/Tests/MathPublicContractCompile.cpp` sources,
   linked only to Core/test support and excluded from the APK.
5. Extend the Android build script to build and copy the native test executable
   to a stable ignored output path.
6. Regenerate all affected projects; never hand-edit generated Visual Studio,
   CMake, Gradle, or Ninja files.

**Exit condition**: The public contract compiles on Windows and Android from
authored inputs, with no dependency on FoundationRenderer, FoundationOS, or
application startup.

### Phase C - Boundary and behavior validation

1. Tighten `verify-foundation-boundary.ps1` so every direct `TheForge`,
   `Common_3/**`, and bare `MathTypes.h` include is detected.
2. Permit `Common_3/Utilities/Math/MathTypes.h` only in the exact
   `Engine/Source/Runtime/Core/Public/Math.h` file; retain the existing two
   private directory exceptions.
3. Add positive and negative boundary fixtures for the gateway, direct math
   includes, and a public consumer that includes the gateway but exposes a raw
   or non-allowlisted foundation math spelling.
4. Add compile-time alias/type-identity coverage and explicit initialization
   examples for all eight aliases; verify that math tests and public-contract
   consumers contain no exact `sizeof`, `alignof`, packing, or compact-SIMD-layout
   assumption.
5. Add deterministic identity, translation, quaternion rotation, TRS,
   inverse, and parent-child composition tests; both platforms compare each
   scalar against the same expected table with epsilon `1e-5f`.
6. Add the Android device runner that pushes the executable and
   `libc++_shared.so`, executes it under `/data/local/tmp`, and propagates a
   nonzero result.

**Exit condition**: Both platforms pass the same contract and behavior cases;
all forbidden direct access fails the architecture gate.

### Phase D - Regression and handoff

1. Run generated-output checks; the Android-prerequisite-isolated Windows
   Debug/Release/Automation matrix; Android prerequisite fixtures; package
   validator self-tests; real Android Debug/Release builds; package-only
   inspection; device math tests; and existing Android smoke/lifecycle
   validation.
2. Record the revalidation rule for every pinned The Forge revision change.
3. Confirm no tests rely on default-initialized values, exact SIMD layout, or raw
   serialization.
4. Update quickstart, test, and Android build documentation with exact commands,
   a compile-proven identity/TRS/tolerant-comparison consumer, explicit timing
   boundaries, prerequisites, and expected outputs.
5. Re-run the cross-document governance audit after all final documentation
   tasks so the final contribution, not only the pre-gateway checkpoint,
   satisfies SC-001.

**Exit condition**: Existing Windows and Android lifecycle behavior remains
unchanged and the feature satisfies every success criterion in `spec.md`.

## Dependency Order

```text
ADR-0006 owner approval + Constitution 3.0.0 + doc sync + governance audit
    -> Math.h gateway + authored build metadata
        -> generated projects + public compile contract
            -> shared convention tests + Android runner
                -> full regression and documentation handoff
```

## Complexity Tracking

No complexity waiver is required. The sole pre-design conflict is resolved by a
major constitution amendment and mandatory implementation order. The plan does
not retain an unexplained constitutional violation.
