# Validation guide for remediation implementation

Feature010 now implements the shared resolver, native suite inventory/runner, compatible checker repairs, GPU ordering, numerical validation and object authority/domain slices. Native input and typed startup content are implemented; asynchronous content/GPU integration and full P1 closure remain pending. See closure.md for evidence and limits.

## Existing host checks

Run from repository root with PowerShell. These commands inspect the current implementation and may reproduce known failures; that failure is baseline evidence, not plan execution.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-world-vocabulary.ps1 -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-forge-math-governance.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-generated-output.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Windows/GenerateJetEngineSolution.ps1
```

Find native MSBuild using vswhere and build each configuration without editing generated files:

```powershell
$vswherePath = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$buildToolPath = & $vswherePath -products * -latest -find 'MSBuild/**/Bin/MSBuild.exe' | Select-Object -First 1
foreach ($buildConfig in @('Debug','Release','Automation')) {
    & $buildToolPath Build/Windows/JetEngine.sln "/p:Configuration=$buildConfig;Platform=x64" /m /nologo
    if ($LASTEXITCODE -ne 0) { throw "Windows $buildConfig failed" }
}
```

Use the target inventory in [validation-matrix.md](validation-matrix.md) to execute all generated test outputs. Current example: `Binaries/Win64/Debug/ObjectRuntimeTests.exe`; runtime/host suites use the `JetEngineSandbox` output prefix. The proposed runner derives paths from metadata.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/render-surface-reload.ps1 -SkipBuild -Configuration Debug -CycleCount 3
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-prerequisite-validation.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-package-validation.ps1 -RunSelfTests
```

On a provisioned Android host:

```powershell
foreach ($buildConfig in @('Debug','Release')) {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -RepositoryRoot (Get-Location).Path -Configuration $buildConfig
    if ($LASTEXITCODE -ne 0) { throw "Android $buildConfig failed" }
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-package-validation.ps1 -Configuration $buildConfig -ApkPath "Binaries/Android/arm64-v8a/$buildConfig/JetEngineSandbox.apk"
    if ($LASTEXITCODE -ne 0) { throw "Android $buildConfig package inspection failed" }
}
```

Historical baseline: package inspection referenced the removed TriangleRenderer.
US1 now inspects SceneRenderer and tests missing source/wrong case; the actual
package entry, diagnostic and ABI checks remain enforced.

## Existing device checks

Implementation-run override (requester, 2026-10-31): use MuMu instead of a
physical device. Select `127.0.0.1:16768` explicitly with `-DeviceKind MuMu` in
the new runner/harness and retain emulator/native-bridge facts. The original
physical-only rule below remains the historical default for other runs.

Select an authorized serial from `adb devices`; do not default to the first/only attached device implicitly. Confirm physical native ARM64, API31+ and Vulkan capability, then set `$deviceSerial` to that chosen value.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-core-math.ps1 -Configuration Debug -DeviceSerial $deviceSerial
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-world-tests.ps1 -Configuration Debug -DeviceSerial $deviceSerial
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/run-android-sandbox-validation.ps1 -Mode Device -DeviceSerial $deviceSerial
```

Repeat applicable native cases in Release and inspect both APKs. Existing harnesses do not automatically cover new object/host/runtime suites; US1 adds that execution path. Observe prompted visuals honestly. Inconclusive surface recreation is not Passed.

## Implemented runner contract

`Tests/Validation/run-validation.ps1` exposes `-Platform Windows|Android|All`, `-Configuration Debug|Release|Automation|All`, `-Scope Fixtures|Native|Device|P1|P2` and optional `-DeviceSerial`. Android does not support Automation; All expands the declared applicability matrix rather than inventing that configuration. The runner creates source/artifact-bound schema1 results under `Saved/Validation/<run-id>/` and returns nonzero for required omissions/non-passing outcomes.

ADR0017 is accepted and this runner is implemented. Validated commands are in `Tests/README.md`. Optional capture/observer fields must never manufacture a visual success.

## Regression scenarios to prove before closure

- US1: stale source check fixed, private relative include rejected, negated-comment declaration rejected, missing suite detected, Windows graph isolated from Android tools.
- US2: submit→resize waits before destroy; failed wait preserves safety; invalid dilation/scaled delta and view construction leave state/output valid.
- US3: client cannot apply; expired close capabilities fail; duplicate/foreign/session-reused IDs never resolve; shutdown/rollback drains admitted objects without resurrection.
- US4: trace actual keyboard/mouse/touch events through producer/normalizer/commit/consumer; two contacts, fast edges, focus, cancel, overflow and resumed baseline; no extra unload-driven gameplay tick.
- US5: cook deterministic typed content for both platforms; run both projects with >128 drawables; cancel at read/decode/upload, close World/reset device, then prove no stale callback or early physical release.
- US6: record approved hardware/workload seed and budgets; exercise sparse slots, dirty/deep hierarchy, mass release and bounded trace/thermal soak; compare normalized correctness across both CPUs.

Required tests must fail on pre-fix behavior and pass after the owning repair. Remove test-only foundation/native include shortcuts; do not hide capability failures behind fakes. Use [matrix](validation-matrix.md) for exact closure statuses and provenance.

## Preconditions added by analysis remediation

Before source migration, verify accepted ADR/index/Constitution4.0.0 metadata. Use manifest-consumers.md to exercise every actual consumer after resolver migration. Record the selected p1-resource-budgets.md profile in T002 before enabling IO/resource/service work. Use NV1/EO1 and the actual asset-session-lifecycle.md integration for regressions, not test-only substitutes. Source/test/docs must co-land under contribution-policy.md. Approval is already recorded and is not requested again.

## No-fork input producer verification

The Forge is unmodified upstream7443530. ADR0019/0020 govern private native
collection; old fork reports do not certify it. Run these actual application
checks after building Debug:

```powershell
Tests/Integration/input-production-windows.ps1
$env:ADB_SERVER_SOCKET='tcp:localhost:5061'
& "$env:ANDROID_SDK_ROOT/platform-tools/adb.exe" connect 127.0.0.1:16768
Tests/Integration/input-production-android.ps1 -DeviceSerial 127.0.0.1:16768 -DeviceKind MuMu
```

The Android injector is authored under Tests/Integration/NativeInput and builds
only to ignored Intermediate. It injects through the OS dispatcher, never into
JetEngine's source transport. Reports correlate actual source, translation,
commitment and game effect, then require zero effects with translation dropped.

## P2 independent World contribution

Build `WorldScaleBenchmark` through the existing native catalog generators, or
run `Tests/Performance/BuildWorldBenchmark.ps1` for an isolated optimized Windows
executable. Pass entity count512,2048 or4096 to the returned executable; raw lines
include correctness, p95/p99, requested heap/allocation counts and peak RSS.
Android helper: `Tests/Performance/RunWorldBenchmarkAndroid.ps1 -DeviceSerial
127.0.0.1:16768 -EntityCount 2048`.
It uses isolated NDK29/API31/NEON/static-libc++ for paired standalone curves;
normal native catalog tests retain the existing project toolchain. All ADB calls
in that helper use the requested serial and daemon5061. Never overlap device
state-changing runs; never run generator fixtures during native builds.

The precise method, paired curves, costs and remaining gates are documented in
[p2-world-measurements.md](p2-world-measurements.md). T085 defines budgets; current T098 results are in p2-acceptance.md.
ADR0021/0022/0023 are Accepted; their implementation and matching evidence are in p2-policy-implementation.md and p2-acceptance.md.

## Accepted-policy contribution commands

- Tests/Validation/export-module-views.ps1 -Platform Windows -RunFixtureTests
- Tests/Validation/export-module-views.ps1 -Platform Android -RunFixtureTests
- Tests/Validation/build-diagnostic-soak.ps1, then run the returned executable
  with1800 (seconds).0 is smoke only.
- Existing native catalogs now execute captured preparation, publication/pin and
  diagnostic oracles in Runtime/Asset/Renderer suites. Preparation workers default
  to0; opt-in1/2 is a constructor policy, not a new host loop.

See p2-policy-implementation.md for contribution outcomes and p2-acceptance.md
for T098 gates/limits. All three focused ADRs are Accepted; no repeated approval.

## Final P2 capture and review

Set ADB_SERVER_SOCKET=tcp:localhost:5061 and connect ONLY127.0.0.1:16768 before
Android scenarios. run-validation.ps1 -Scope P2 -Platform All -Configuration Debug
-DeviceSerial 127.0.0.1:16768 -DeviceKind MuMu -P2DurationSeconds 1800 captures real
applications sequentially. Shorter runs are smoke only. assess-p2-live.ps1 checks
saved cadence/CPU upper bounds/native GPU/RSS/resources/coverage. Raw capture is
partial, never full milestone acceptance. With -MilestoneEvidencePath, Scope P2
requires the reviewed current-source/profile/hash-bound P2RequiredLegs bundle.
Preserve old Failed/Inconclusive results. Physical thermal/battery and successful
TSan are explicitly unmeasured under the accepted MuMu profile; worker0 remains
default. See closure.md for final reports, limitations and migration details.
