# Quickstart: World Entity and Transform Validation

This guide describes the expected validation flow after the implementation
tasks from this feature are complete. Run commands from the repository root.

Details of the behavior being validated live in the contract and data model,
not here: [world-entity-contract](./contracts/world-entity-contract.md),
[data-model](./data-model.md).

## Prerequisites

- ADR-0008 is accepted (it was, 2026-08-08). Implementation must not merge
  before it is.
- The Forge submodule is present at the pinned commit.
- Windows builds have Visual Studio/MSBuild with the repository's supported
  toolset.
- Android builds have the repository's supported JDK, SDK, NDK, CMake,
  Gradle, and ADB setup.
- Android behavioral validation has a supported ARM64 device connected.

## 1. Verify the architecture gates

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1
```

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-world-vocabulary.ps1
```

Expected results: no foundation include appears anywhere new; the second
script (new in this feature) passes, proving `Engine/Source/Runtime/World`
contains none of the reserved gameplay vocabulary (actor, pawn, controller,
game mode, camera) while its contract grows for the first time.

## 2. Generate and validate Windows outputs

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Windows/GenerateJetEngineSolution.ps1
```

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-generated-output.ps1
```

Expected result: the `World` and `WorldTests` targets pick up the new entity
sources from the authored manifest; no generated file is hand-edited.

## 3. Build and run the headless entity validation

The primary gate for this feature. No GPU, no window.

```powershell
msbuild Build/Windows/JetEngine.sln /m /p:Configuration=Debug /p:Platform=x64 '/t:WorldTests;JetEngineRuntimeTests;HeadlessHostTests;SandboxPublicContractCompile'
```

```powershell
./Binaries/Win64/Debug/WorldTests.exe
```

```powershell
./Binaries/Win64/Debug/JetEngineRuntimeTests.exe
```

```powershell
./Binaries/Win64/Debug/HeadlessHostTests.exe
```

Expected results:

- Identity: default-constructed identities are invalid; created identities
  are valid, distinct, and alive; identities from a stale generation are
  rejected by every operation without observable mutation; an identity
  issued by a *different* World — same slot index, same generation — is
  rejected identically, so carrying a handle across a world transition
  cannot silently name an unrelated entity.
- Destruction: an entity destroyed during an update is still alive until the
  frame's release phase and not alive after it; a duplicate destroy request
  is a safe no-op; slot reuse issues a new generation and the old identity
  stays permanently rejected.
- The phase-order suite proves entity destruction is applied only inside the
  `DeferredRelease` phase — using a real entity; the synthetic release-token
  API no longer exists to test.
- Creation is rejected with a named failure while the world is ending play.
- Transforms: a new entity has identity local and world placements; local
  TRS values round-trip within epsilon; a three-level hierarchy produces
  `parent.world * child.local` at every level; reparenting and local edits
  dirty exactly the affected subtree; destroying a parent detaches surviving
  children to roots keeping their local placements.
- The convention suite covers `ToWorldMatrix` against the pinned TRS
  composition from 003.05.
- `JetEngineRuntimeTests` (surface-lifecycle suite, driven by the null
  graphics device) creates an entity with a non-identity transform, survives
  a surface unload/reload with identity, liveness, and transform unchanged,
  and confirms final shutdown still destroys the World and its entities.
- `HeadlessHostTests` remains green, proving the extended World contract
  still runs with no foundation application host.
- The public-contract compile target proves the entity API exposes no
  pointer or reference into World storage and no graphics or gameplay type.

## 4. Run the Windows surface-reload regression

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/render-surface-reload.ps1
```

Expected result: unchanged pass from 004, plus the new assertions — the
Sandbox marker entity's identity and non-identity transform are recorded
before the reload and identical after it; `WorldId` unchanged; final
shutdown trace shows the World destroyed.

## 5. Validate the Android build and device behavior

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1
```

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1
```

Expected result: native compilation of the extended `World` module succeeds
for arm64-v8a, and the new `JetEngineWorldTests` executable is produced
alongside `JetEngineCoreMathTests`.

With a device connected:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-world-tests.ps1
```

Expected result: the entity, transform, and hierarchy suites pass on the
device — this is the measurement behind SC-002's "identical results on both
supported platforms", proving the TRS composition and hierarchy propagation
behave the same on NEON as on SSE rather than being assumed to.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-surface-resume.ps1
```

Expected result: across a real surface teardown/recreation, the logged
markers show the same `WorldId`, the same `EntityId`, liveness unchanged,
and the same transform values; final shutdown still destroys the World.

## 6. Confirm the roadmap gate

All of roadmap items 003.06-003.14 are checked off, the supersession note
remains lifted, and Sequence 3 (RenderScene boundary) is unblocked.
