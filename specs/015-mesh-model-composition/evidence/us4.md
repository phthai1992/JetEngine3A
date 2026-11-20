# Feature 015 — US4 Evidence (T055–T075)

Scope: Reusable multi-part model authoring (`.jetmodel` + `.jetmodel.meta`), `AssetKind::ModelDocument` (`Kind = 6`, `JETCOOK2`/`DVAL1`), SceneFramework `Model-v1` & `Level-v4` (`preparedModels`, `runtimeMaterials`, `object.model`, `nodeOverrides`) codecs, unique `4 MiB` `PlanPool` `PreparedModelStore` + transient `PreparedLevel` disposal, GameFramework `PlayLevel::FindPreparedModel` / `CreateModel` / batch lease admission & finite managed composition, real `House`/`Assembly` project models + Level-v4 `MeshModelEntry` preflight, dual-compiler layout accounting, and US4 Windows/Android native/fixture exit controls. Full production 12-instance / 100-cycle / pixel screenshot runs and default-profile packaging integration belong to US5 (`T076`–`T085`) and US6 (`T086`–`T099`).

## Retained Iterative Controls & Caught Issues (T055–T075)

Earlier failed/iterative attempts under `Saved/Validation/015/us4/` remain preserved untouched:
- `t055-red`, `t055-red2`: TDD red-phase compilation failures before `ModelDocument`, `ModelSourceTests`, and `PreparedModel` symbols existed.
- `t060-win*`, `t060-android-both.log`, `t060-deps.log`: precursor project-private consumer gate (`evidence/model-consumers.md`) executed before shared extraction (`T061`–`T072`).
- `t064-win*`, `t068-win*`, `t072-win*`: incremental implementation checks during `ModelDocument`, `LevelDocument`, `PreparedModelStore`, `PlayWorldState`, and `PreparedModelTests` development (caught `ContentSessionLease` missing virtual forwards in `PlayApplication.cpp`, `WorldStartupPolicy::Deferred` poll waits, copy-before-shutdown in `PreparedModelTests`, `VerifyCookedClosure.ps1` `Kind -gt 6`, and `MemoryByteSource::Cancel` vs `Release` state in `PreparedModelLimitsTests.cpp`).

## Capability Proofs Verified in US4

1. **Four-Node Model Composition & Repeated Independent Instances**:
   - `WorldLevelToolTests` (`35/35`): `ModelSourceTests` verifies `.jetmodel` v1 scaffold, legacy singular material + sectioned keyed default parsing/canonicalization, forbidden scene visibility/materials, acyclic TRS parent checks, and unchanged v1–v3 vectors.
   - `SceneFrameworkTests` (`35/35`): `ModelDocumentTests` and `PreparedModelLimitsTests` verify `kind = 6, semanticVersion = 1` envelope validation, `1..63` ordered nodes, forward-parent validation, key uniqueness, no nested recipe/code factory, mixed visual rejection, immutable `PreparedModelStore` (`<= 64` models, `<= 64` layouts, `<= 16` batches, `<= 4` prep slots), transient `PreparedLevel` disposal after `FinishOpening(..., true)` while retaining batching, and exact-limit / one-over `PlanPool` rollback.
   - `GameFrameworkTests` (`232/232`): `PreparedModelTests` and `PlayComponentLimitsTests` prove `FindPreparedModel` (`Preparing`/`Ready` qualification), `CreateModel` (immediately `Pending`, transitions cleanly to `Ready` at finite boundary without owner hook replay), per-instance root TRS / visibility / node TRS / material overrides without mutating sibling instances or immutable model definitions, `legacySingleton` + `ModelNode` baseline reset/clear recovery, credit reservation & non-reentrant `OnCompose` rejection, exception/rollback cleanup, unsafe-close `Pending` cancellation, expired old-Level refs (`Cancelled`), and off-thread rejection (`ThreadViolation`).
2. **Data-Only Preload & Non-Residency of Unused Defaults**:
   - Real opt-in Level-v4 `MeshModelEntry` preflight (`House.jetmodel` in Sandbox; `Assembly.jetmodel` in ContentValidation) mixes sectioned (`HouseShell`/`AssemblyShell`) and legacy (`Scene`/`Streaming01`) nodes alongside `runtimeMaterials` (`Streaming03`) with `gameplayConstructors = 0`, while preserving existing `unused_nonzero` non-residency in `SceneFrameworkTests` (`LevelContentSessionTests` & `PreparedLevel`).
3. **Cross-Compiler Layout & Budget Conformance (`T074`)**:
   - Full Windows MSVC x64 and Android Clang ARM64 (`NDK r21e`) size tables, `4 MiB` Framework metadata, unique `4 MiB` `PlanPool`, `4 MiB` World transform capture, `8 MiB` native pool, `160 B` / `64 B` records, `<= 4096 B` (`3616 B`) `StaticMeshComponent`, and exact-limit / one-over / unsafe-close verification are documented in [layout-accounting.md](layout-accounting.md).

## Exit Verification Runs (`T075`)

### 1. Windows Native (`LevelStreaming / Sandbox / Debug`)
Command: `Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds @('AssetFormatTests','SceneFrameworkTests','GameFrameworkTests','WorldLevelToolTests','CombinedTests','GameFrameworkPublicContract','PublicContract','SandboxLevelStreamingContentCheck') -OutputDirectory 'Saved\Validation\015\us4\t075-win-native-sandbox'`
Receipt: [report.json](../../../Saved/Validation/015/us4/t075-win-native-sandbox/Windows-Debug/report.json) — **`Passed`** (`310,983 ms`, Rev `ef77bde646ac2fb4f6c538b5ea741c185c63ac97`)

| Suite | Status | Passed / Total | Duration (ms) | Notes |
| --- | --- | ---: | ---: | --- |
| `AssetFormatTests` | Passed | 34 / 34 | 356 | Includes `Kind = 6` catalog/validation |
| `SceneFrameworkTests` | Passed | 35 / 35 | 1056 | Includes `ModelDocumentTests` & `PreparedModelLimitsTests` |
| `WorldLevelToolTests` | Passed | 35 / 35 | 5169 | Includes `ModelSourceTests` |
| `GameFrameworkTests` | Passed | 232 / 232 | 54865 | Includes `PreparedModelTests` & `PlayComponentLimitsTests` (`T074`) |
| `CombinedTests` | Passed | 225 / 225 | 3226 | Core/World/Render/Runtime integrated suite |
| `SandboxLevelStreamingContentCheck` | Passed | 1 / 1 | 302 | `worlds=3;levels=4;objects=3;components=0;catalog=34;planPeak=1280;gameplayConstructors=0` |
| `GameFrameworkPublicContract` | Passed | Compile (0/0) | 303 | Includes `mesh-model-authoring.cpp` + negative contracts |
| `PublicContract` | Passed | Compile (0/0) | 315 | Sandbox public contract compile |

### 2. Windows Native (`LevelStreaming / ContentValidation / Debug`) & Opt-In Real Models
- `ContentValidationLevelStreamingContentCheck` (`Saved/Validation/015/us4/t075-win-native-cv/Windows-Debug/ContentValidationLevelStreamingContentCheck.log`): **`1/1 Passed`** (`35,921 ms`, `worlds=3;levels=4;objects=3;components=0;catalog=34;planPeak=1280;gameplayConstructors=0`).
- **Real `House` & `Assembly` Opt-In Cook + Production Preflight** (`Saved/Validation/015/us4/t075-optin-models`):
  - `SandboxLevelStreamingContentCheck.exe ... --level-roots-only`: **`1/1 Passed`** (`real-codec cooked preflight;worlds=0;levels=8;objects=9;components=15;catalog=43;planPeak=56656;gameplayConstructors=0`).
  - `ContentValidationLevelStreamingContentCheck.exe ... --level-roots-only`: **`1/1 Passed`** (`real-codec cooked preflight;worlds=0;levels=8;objects=9;components=15;catalog=43;planPeak=56688;gameplayConstructors=0`).

### 3. Windows Fixtures & Architecture Boundaries (`Legacy / Debug`)
Command: `Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Fixtures -CheckIds @('ModuleDependencies','WorldLevelCooker','MeshSectionsOptIn') -OutputDirectory 'Saved\Validation\015\us4\t075-win-fixtures'`
Receipt: [report.json](../../../Saved/Validation/015/us4/t075-win-fixtures/Windows-Debug/report.json) — **`Passed`** (`146,228 ms`):
- `WorldLevelCooker`: **`Passed`** (`21,322 ms`)
- `MeshSectionsOptIn`: **`Passed`** (`87,895 ms`)
- `ModuleDependencies`: **`Passed`** (`36,594 ms`)

### 4. Android ARM64-v8a / MuMu (`LevelStreaming / Debug`, `127.0.0.1:7555`, Android API 35, `ASUS_AI2201_A`)
- **Sandbox Validation** (`Saved/Validation/015/us4/t075-android-sandbox/Android-Debug/report.json`): **`Passed`** (`311,982 ms`, `clang 9.0.9`, NDK `21.4.7075529`):
  - `AssetFormatTests`: **`34 / 34 Passed`** (`298 ms`)
  - `SceneFrameworkTests`: **`35 / 35 Passed`** (`1,456 ms`)
  - `GameFrameworkTests`: **`232 / 232 Passed`** (`39,080 ms`)
  - `GameFrameworkPublicContract`: **`Passed`** (`266 ms`)
  - `PublicContract`: **`Passed`** (`223 ms`)
- **ContentValidation APK Build** (`Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project ContentValidation -CompositionProfile LevelStreaming`): **`Android Debug APK build passed`** (`JetEngineContentValidation.apk`, `11,859,012 B`).
