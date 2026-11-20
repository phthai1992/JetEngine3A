# Validation and acceptance

Scope: selecting checks, executing matrices and interpreting evidence. Owner: validation maintainers. Reviewed: 2026-11-12.

Validate the behavior changed by a contribution, then execute the agreed acceptance
matrix when the feature is ready. The [validation inventory](../../Tests/Validation/JetEngineValidation.psd1)
declares suites and platform exclusions; the [module catalog](../../Scripts/Build/JetEngineModules.psd1)
defines their owners and dependencies. Constitution VI requires proportional
verification. Closed feature matrices remain historical delivery records.

## Choose the verification scope

| Change | Development checks | Acceptance |
| --- | --- | --- |
| Documentation prose or links | Documentation verifier and affected governance checks | No native rerun unless build inputs, generated references or executable examples change |
| Local implementation | Owning suite and affected integration tests | Affected platform/configuration coverage |
| Public headers or shared module behavior | Owner and dependent-consumer suites; public compile contracts on supported compilers | Agreed compatibility matrix |
| Build, cooker, composition or package inputs | Generator/cooker fixtures, compiler includes and affected native/package builds | Affected project/profile/platform matrix |
| Lifecycle, scheduling or GPU lifetime | Deterministic contracts and relevant real-application workloads | Agreed production, lifecycle and device observations |

A focused result proves its named selection. It does not close a full inventory or
milestone. Legacy and PlayObjects remain supported compositions alongside
LevelStreaming; both Sandbox and ContentValidation retain their independent
application/content acceptance. A documentation edit does not reopen a closed
feature's complete historical matrix.

ADR-0027 components and Level-v3 are implemented. Their
[platform matrix](../../specs/014-playobject-components/evidence/platform-matrix.md),
[layout accounting](../../specs/014-playobject-components/evidence/layout-accounting.md)
and [production observations](../../specs/014-playobject-components/evidence/production.md)
retain actual source/profile/project/device scope. Existing baseline/native
compile success alone cannot satisfy component or device acceptance; synthetic
assessor controls, native execution and observed output remain distinct.

## Run a selection

Use Windows PowerShell 5.1 with process-local `-ExecutionPolicy Bypass`. These
commands run from the repository root. `-List` prints the selection without building,
executing tests or accessing a device.

```powershell
# Inspect registered suites for the selected composition.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Scope Native -CompositionProfile LevelStreaming -List

# Run one suite during development.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -SuiteIds WorldTests

# Include suites owned by EngineRuntime and its transitive dependent modules.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Module EngineRuntime

# Run a specific architecture check and its negative controls.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Scope Fixtures -CompositionProfile LevelStreaming -CheckIds ModuleDependencies
```

`-SuiteIds` and `-Module` are alternative Native selectors. `-CheckIds` selects
Fixture checks. Unknown or duplicate suite/check IDs fail before execution. Omit
selectors to require the complete applicable inventory. Reports record `Coverage`
as `Full` or `Focused`; focused reports cannot satisfy full milestone evidence.
Fixture checks run once per platform even with `-Configuration All`.

The single-selection runner retains Legacy/Sandbox defaults for existing callers.
Specify the profile and project explicitly in repeatable workflows. Windows Native
builds the solution for both production projects. Android compilation/package
inspection and authorized device execution are distinct; see [Android](../Build/Android.md).

## Execute and resume a matrix

The [matrix runner](../../Tests/Validation/run-validation-matrix.ps1) executes
selections sequentially and archives each completed report's observed artifacts
before another build can relink shared outputs.

```powershell
# Inspect the full Windows plan: 18 native selections and one fixture selection.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation-matrix.ps1 -Platform Windows -List

# Execute the Windows matrix into a new directory.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation-matrix.ps1 -Platform Windows -OutputDirectory Saved/Validation/windows-acceptance

# Continue the same frozen-source matrix after interruption.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation-matrix.ps1 -Platform Windows -OutputDirectory Saved/Validation/windows-acceptance -Resume
```

Project, composition and configuration each accept `All` or one named value.
`-Scope Native` selects native cells; `-Scope Fixtures` selects platform fixtures;
the default runs both. A complete Windows/Android native plan has 18 Windows and
12 Android cells, plus one fixture selection per platform. Android execution
requires explicit `-DeviceSerial`, `-AdbServerPort` when applicable, and
`-DeviceKind NativeArm64|MuMu`; no device is selected implicitly.

Resume requires the same source revision, native input fingerprint, selection and
device identity. It verifies report/archive hashes and the current toolchain.
Passed cells with intact archives survive later relinks of shared build outputs.
Failed, interrupted, missing or changed cells receive new attempt directories.
Source changes require a new matrix directory. Original reports and prior run
summaries remain intact; `latest.json` points to the newest summary.

A validation matrix covers its declared native/fixture selections. Production,
lifecycle, numerical/GPU and other feature-specific milestone legs still require
their own observed evidence. `-Scope P1`/`Device` and reviewed P2 bundles retain
their explicit milestone requirements.

## Reuse and provenance

The single-selection runner reuses a build only after checking its source,
toolchain, composition, production artifact, suite inventory and fixture hashes.
Receipts are isolated by platform, configuration, profile and project, including
Legacy. The first Windows build writes separate receipts for both applications.

Prepared fixtures and public compile contracts live under ignored
`Saved/Validation/cache/v1`. Keys bind the source revision/native fingerprint,
platform, toolchain and relevant environment. Compile contracts retain every
positive/expected-failure probe, raw compiler log and resolved header dependency;
MSVC initializes its developer environment once per checker execution.

Windows suite execution can be shared between project selections only when profile,
configuration, suite, binary, fixture bytes/path, runtime files and execution
environment match. Each report keeps its selected application's own composition
and artifact binding. Android device suites execute on the explicitly selected
target; they do not inherit Windows execution evidence.

Reused results reference the original receipt and its hash. Raw logs and input/output
artifacts are verified before use. Incomplete or non-passing attempts never publish
a reusable receipt. `-Fresh` bypasses earlier cached preparation, compile and suite
results and invokes the build again; native build tools may still build incrementally.
`-SkipBuild` requires an existing valid build receipt. Neither switch weakens source
or artifact checks. A report directory is never overwritten by a second execution.

A newer failed, interrupted or damaged cache attempt blocks fallback to an older
success for the same input key. Execute it successfully again before reuse. Run
native build/validation processes sequentially when they share generated roots.

Reports include total duration, command timings and suite execution/reuse details.
Compare preparation, compilation and test costs separately. Cache availability
affects validation speed; it does not establish engine frame-time performance.

## Additional checks and result interpretation

| Check | Entry point |
| --- | --- |
| Documentation, links and protected history | `python Tests/Documentation/verify-documentation.py` |
| Spec Kit recovery | `Tests/Maintenance/test-speckit-update.ps1` |
| Constitution and approvals | `Tests/Architecture/verify-forge-math-governance.ps1` |
| Source/native containment and checker fixtures | `Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests` |
| Module ownership and compiler dependencies | `Tests/Architecture/verify-module-dependencies.ps1` |
| Validation reuse and resume negative controls | `Tests/Validation/test-validation-reuse.ps1` |
| Evidence and resource-profile binding | `Tests/Validation/test-evidence.ps1`, `test-p2-live-evidence.ps1`, `test-resource-profile.ps1` |

Full audits use tracked/catalog inventories independently of `.rgignore`. Receipts
bind actual [resource-profile bytes](resource-budgets.md); changed or missing
profiles invalidate stale bindings. Historical receipts retain their original hashes.

Only Passed satisfies a required gate. Failed, Deferred, Inconclusive, unsupported
and undeclared NotApplicable retain their meanings. Synthetic controls verify the
assessment tooling; they are not production acceptance. Diagnostic overflow or
export loss invalidates affected observation intervals. Preserve failed and
interrupted reports.

Windows and selected MuMu observations do not establish physical ARM64, OS-native
TERM/INIT, thermal/battery, TSan/race-free or universal frame-time results.
Requested/category/sample maxima are not total-process allocation peaks.
[Historical features](../../specs/README.md) retain the exact remaining obligations.

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented and verified in scoped Windows D3D12 and explicitly selected MuMu Android Vulkan Debug acceptance; physical ARM64, OS-native TERM/INIT, thermal/FPS, and TSan remain outside closure.**

Feature 015 adds `MeshModelCooker`, `MeshModelCookerAndroid`, `MeshModelWindowsEvidence`, `MeshModelAndroidEvidence`, `MeshSectionsOptIn`, and separate Debug-only `MeshModelProduction` runners (`Tests/Integration/mesh-model-production-windows.ps1` and `Tests/Integration/mesh-model-production-android.ps1`), leaving existing Feature 014 `ComponentEvidence` and native suites intact. Release builds report `Inconclusive` for the Debug-only production probe and retain separate native/compile coverage. Direct visual observations are kept separate in [visual observations](../../specs/015-mesh-model-composition/evidence/visual-observations.md).

Authority: [ADR-0028](../Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Scoped evidence: [platform matrix](../../specs/015-mesh-model-composition/evidence/platform-matrix.md), [production](../../specs/015-mesh-model-composition/evidence/production.md), and [traceability](../../specs/015-mesh-model-composition/evidence/traceability.md).
