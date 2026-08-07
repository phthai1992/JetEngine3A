# Quickstart: Core Lifecycle Architecture Validation

This guide describes the expected validation flow after the implementation tasks
from this feature are complete. Run commands from the repository root.

Details of the behavior being validated live in the contracts, not here:
[engine-session-lifecycle](./contracts/engine-session-lifecycle.md),
[world-lifetime-contract](./contracts/world-lifetime-contract.md),
[game-instance-contract](./contracts/game-instance-contract.md).

## Prerequisites

- ADR-0007 is accepted. Implementation must not merge before it is.
- The Forge submodule is present at commit
  `7443530ef7e888771f307de74b7872becfd64450`.
- Windows builds have Visual Studio/MSBuild with the v142 toolset.
- Android builds have the repository's supported JDK, SDK API 31+, NDK r21e,
  CMake, Gradle, and ADB setup.
- Android behavioral validation has an API-31-or-newer ARM64 device connected.

## 1. Verify the architecture gates

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1
```

Expected result: unchanged from today. The new world module and the headless host
introduce no foundation include; the headless host contains no foundation
application type.

## 2. Generate and validate Windows outputs

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Windows/GenerateJetEngineSolution.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-generated-output.ps1
```

Expected result: the generated solution contains the new world module target and
the new test targets, and no generated file has been hand-edited.

## 3. Build and run the headless lifecycle validation

This is the primary gate for this feature. It requires no GPU and no window.

```powershell
msbuild Build/Windows/JetEngine.sln /m /p:Configuration=Debug /p:Platform=x64 '/t:JetEngineTests;SandboxPublicContractCompile'
```

```powershell
./Binaries/Win64/Debug/JetEngineTests.exe
```

Expected results:

- The headless host drives a full session — initialize, open the startup world,
  update, load a surface, lose the surface, keep updating, restore the surface,
  open a second world, shut down — with no graphics device present.
- The play-session identity is unchanged across both world transitions; the world
  identity and world generation differ for each world.
- Every operation attempted from a state it is not permitted in returns a named
  invalid-transition failure and changes nothing observable.
- The recorded phase sequence matches the documented order, and no world or object
  is released outside its designated phase.
- Final teardown completes exactly once, including after an injected startup
  failure at each injectable stage.
- The public-contract compile target builds with no graphics, frame, command, or
  presentation-surface type reachable from the game contract.

## 4. Verify gameplay continues without a surface

Covered by the headless run above, and asserted explicitly:

- The update counter advances on every update during the surface gap.
- The presented-frame counter advances zero times during the gap.
- Accumulated world time advances continuously across the gap.
- The world identity is unchanged after the surface is restored.

## 5. Run the Windows entry-lifecycle regression

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/run-entry-lifecycle-validation.ps1
```

Expected result: existing startup, resize, device-reset, and shutdown behavior is
unchanged. The lifecycle artifact now also reports the world generation and a
`world.open` / `world.close` event pair.

## 6. Build Android Debug and Release

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Release
```

Expected result: the world module and the renamed game contract compile for ARM64
with no new Android, graphics, or foundation dependency.

## 7. Run the Android surface-recreation validation

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-surface-resume.ps1
```

Expected result: on observing the pinned `term window` marker and the correlated
surface-recreation sequence, the play-session identity, the world identity, and the
world generation are all unchanged across the surface replacement. A bounded run
that never observes the marker remains inconclusive rather than passing, unchanged
from today.

## 8. Confirm the sample renders identically

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/entry-lifecycle-smoke.ps1
```

Expected result: the sample project's rendered output is unchanged on Windows, and
the Android device smoke run produces the same visual result, after the sample has
stopped owning any GPU resource.

## Failure triage

| Symptom | Most likely cause |
|---|---|
| Play-session identity changes across a transition | The transition destroyed more than the world; check the six-step protocol order |
| Update counter stalls while a surface is missing | The two state axes are still coupled, or the counters are still shared |
| A release is observed outside the deferred-release phase | A release is being applied at request time instead of being queued |
| Final teardown runs twice | The engine is still finalizing itself from inside an operation |
| Android build fails after a green Windows build | Only one of the two build manifests was updated |
