# Quickstart Execution Record (T036)

**Feature**: 005-world-entity-transform
**Executed**: 2026-08-12, Windows 11 Pro 26200, MSVC v142 toolset, NVIDIA RTX 5060 Ti
**Scope**: [quickstart.md](./quickstart.md) steps 1-4 end-to-end, plus the parts
of step 5 reachable without ARM64 hardware.

## Step 1 — Architecture gates

| Command | Result |
|---|---|
| `Tests/Architecture/verify-foundation-boundary.ps1` | **Pass** — no foundation include appears outside the approved boundaries |
| `Tests/Architecture/verify-world-vocabulary.ps1` | **Pass** — 13 files scanned in `Engine/Source/Runtime/World`, no reserved gameplay vocabulary |

`verify-world-vocabulary.ps1` is new in this feature. It matches against
case-split identifier tokens rather than a word-boundary regex, so
`activeCameraIndex` is caught and `refactor` is not. Lines that *state* the
prohibition are allowed — otherwise the module README and the class comment on
`World`, both of which name the banned words in order to forbid them, would
fail the rule they document. Its fixture self-test
(`-RunFixtureTests`: 2 valid, 4 invalid fixtures) passes.

Also run, though not part of step 1: `verify-generated-output.ps1` and
`verify-forge-math-governance.ps1` — both pass.

## Step 2 — Generate and validate Windows outputs

| Command | Result |
|---|---|
| `Scripts/Build/Windows/GenerateJetEngineSolution.ps1` | **Pass** — 15 projects generated |
| `Tests/Architecture/verify-generated-output.ps1` | **Pass** — deterministic hash `28e14cc6df06…f09d37` |

The `World` and `WorldTests` targets pick up the new entity sources from the
authored manifest. No generated file was hand-edited. `World`, `JetEngineRuntime`,
`Sandbox`, `JetEngineSandbox`, `JetEngineRuntimeTests`, `WorldTests`, and
`HeadlessHostTests` gained `UsesFoundationMath` in the manifest because
`World.h` now reaches the math gateway transitively.

## Step 3 — Headless entity validation (the primary gate)

Built and run in **all three** configurations, not only Debug.

| Executable | Debug | Release | Automation |
|---|---|---|---|
| `WorldTests.exe` | 33/33 | 33/33 | 33/33 |
| `JetEngineSandboxRuntimeTests.exe` | 30/30 | 25/25 | 30/30 |
| `HeadlessHostTests.exe` | 3/3 | 3/3 | 3/3 |
| `JetEngineSandboxTests.exe` | 38/38 | 33/33 | 38/38 |
| `SandboxPublicContractCompile.exe` | exit 0 | exit 0 | exit 0 |
| `JetEngineSandboxForgeBackendTests.exe` | 4/4 | 4/4 | 4/4 |
| `JetEngineSandboxFoundationHostTests.exe` | 2/2 | 2/2 | 2/2 |

Release runs fewer cases because the diagnostics-gated tests compile out
(`JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=0`), which is the configuration's
intended behaviour rather than a gap.

Note: the quickstart names `JetEngineRuntimeTests.exe`. The generator maps that
project to the approved binary family, so the produced file is
`JetEngineSandboxRuntimeTests.exe`.

**One stale-output finding.** `Binaries/Win64/<Config>/JetEngineTests.exe`,
dated 2026-08-02, failed `LifecycleObserverTests.cpp:259`. It is an orphan from
before the target was renamed to `JetEngineSandboxTests`; no current target
emits that name, and its live equivalent passes. Removed from all three
configurations as disposable generated output (Constitution VII). Every
remaining executable passes in every configuration.

## Step 4 — Windows surface-reload regression

| Command | Result |
|---|---|
| `Tests/Integration/render-surface-reload.ps1 -CycleCount 20 -Configuration Debug` | **Pass** |

```
[PASS] 20 scripted cycles preserved session 1; final surface generation 21.
[PASS] Marker entity 1:0:1 unchanged across 923 samples spanning 20 surface generations.
```

This is a real GPU run driving 20 scripted resize / minimise / restore cycles.
The Sandbox marker entity's identity and non-identity placement are byte-identical
across every one of them, `WorldId` is unchanged, and the trace still records the
World being closed at shutdown. The marker payload format and why it lives in its
own `gameDiagnostics` array are recorded in [trace-marker-path.md](./trace-marker-path.md).

## Step 5 — Android

| Command | Result |
|---|---|
| `Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1` | **Pass** |
| `Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug` | **Pass** — APK 9,690,549 B; `JetEngineCoreMathTests` 671,640 B; `JetEngineWorldTests` 1,372,160 B |
| `Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Release` | **Pass** — APK 7,560,801 B; `JetEngineCoreMathTests` 617,840 B; `JetEngineWorldTests` 1,576,432 B |
| `Tests/Integration/android-world-tests.ps1 -Configuration Debug` | **Pass, with a caveat** — 33/33 |
| `Tests/Integration/android-world-tests.ps1 -Configuration Release` | **Pass, with a caveat** — 33/33 |
| `Tests/Integration/android-core-math.ps1 -Configuration Debug` | **Pass, with a caveat** — 7/7 |
| `Tests/Integration/android-surface-resume.ps1` | **Not run** — needs a real device |

### The caveat on the device runs

The only connected target was a **MuMu emulator**, which reports:

```
ro.product.cpu.abi     = x86_64
ro.product.cpu.abilist = x86_64,arm64-v8a,x86
```

arm64-v8a is provided by a **binary-translation layer**, not ARM silicon. The
executed binary is genuinely the NDK's arm64/NEON output, so this is materially
stronger than "compiled but never run" — which is the gap research R11 exists to
close — but it is **not** a native-hardware measurement, and it does not on its
own close SC-002.

`android-world-tests.ps1` encodes this rather than hiding it: it reads
`ro.product.cpu.abi`, warns, returns `NativeArm64Silicon = False`, and prints a
different closing line stating that a native arm64 run is still required.

`android-surface-resume.ps1` was not run at all: it depends on a real Android
surface teardown/recreate producing the `the-forge-app` / `term window` marker,
which the emulator does not reproduce. Its logic was instead validated by its
own self-test suite (`-RunSelfTests`), which now covers marker survival with 1
positive and 7 negative cases — changed placement, reissued generation,
`alive=0`, mismatched world tag, incomplete payload, wrong schema, and markers
that fail to bracket the reload.

## Outstanding after this run

1. **Native ARM64 device run** for `android-world-tests.ps1` — closes SC-002.
2. **Native ARM64 device run** for `android-surface-resume.ps1` — closes the
   device leg of SC-003 / roadmap 003.14.
3. **Diagnostic on `CreateEntity` rejection** is not wired. The rejection
   returns the invalid identity per the contract, but no diagnostic is
   recorded: `World` has no route to a `DiagnosticRecorder`, and giving it one
   would change the `World` / `WorldContext` / `EngineRuntime` construction
   signatures. Deliberately deferred, not overlooked.
4. `verify-foundation-boundary.ps1 -RunFixtureTests` reports success but leaks a
   non-zero `$LASTEXITCODE` from its invalid-fixture child processes, so a
   caller that checks the exit code sees a false failure. Pre-existing; the new
   `verify-world-vocabulary.ps1` avoids it with an explicit `exit 0`.
