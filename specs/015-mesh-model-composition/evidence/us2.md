# Feature 015 — US2 Evidence (T033–T043)

Scope: Per-instance named material slot overrides, atomic selection transactions, origin/presence masks (`ModelNode`, `MeshDefault`, `InstanceOverride`), bounded public enumeration, cold legacy isolation, failure attribution (`failingSlot`, `failingSection`, `failingMaterial`, `failingOrigin`), and dual-compiler public contracts. Physical ARM64 device execution remains `Deferred` to US6 (`T094`/`T096`).

## Three-Instance Oracle & Shared Geometry Proof

- Oracle test: `US2 Three-instance oracle leaves sibling A/C and untargeted slots unchanged with shared mesh geometry` in `Framework/Source/GameFramework/Tests/MeshSlotOverrideTests.cpp` (lines 1012–1081).
- Setup: Three `StaticMeshComponent` instances (`comp_a`, `comp_b`, `comp_c`) on one owner sharing `cat.files[6]` (`JETCOOK3` sectioned mesh) with initial `ModelNode` baseline at used slot `s0` (`cat.MatB()`) and `MeshDefault` at used slot `s1`.
- Mutation: `comp_b.SetMaterialOverride(slot[s1].key, cat.MatUnused())` mutated only `comp_b` slot `s1` to `InstanceOverride` (`cat.MatUnused()`), keeping `comp_b` slot `s0` at `ModelNode` (`cat.MatB()`).
- Siblings & Shared Resources: `comp_a` and `comp_c` retained `ModelNode` at `s0` and `MeshDefault` at `s1`; after stepping and rendering, `Runtime::ContentResources()` reported **`meshes == 1`** (unchanged shared geometry count) and **`tuples == 2`**.
- Tiny-limit & eviction/failure proofs: `US2 64-tuple logical cap includes prepared, hidden, Ending, and ignores identical tuples`, `US2 Unused slot override shares logical tuple and does not allocate new selection`, `US2 Legacy and sectioned lanes remain isolated and reject cross-mode mutation`, `US2 Failing used slot material propagates failingSlot, failingSection, failingMaterial, and failingOrigin end-to-end`, `US2 Mid-session selection replacement frees superseded materials while preserving live renders`, `US2 RenderCore and Renderer attribute failed used slot material across CPU and upload failures`, `US2 Cold legacy pair on JETCOOK3 mesh rejects Unsupported without poisoning shared sectioned selection`, and `V4 direct jet.mesh v2 initial overrides preserve stable slot order, InstanceOverride origin, and baseline hook`.

## Verification Runs

### 1. Focused Windows Native Matrix (`T043`)
Command: `Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -SuiteIds AssetFormatTests,RenderCoreTests,RendererTests,WorldTests,SceneFrameworkTests,GameFrameworkTests,WorldLevelToolTests,RuntimeTests,GameFrameworkPublicContract,PublicContract -OutputDirectory Saved/Validation/015/us2/t043-focused-win-final`
Result: **`Passed`** (`DurationMilliseconds: 290796`, `CatalogHash: B67831A5EB12EBD45FFDD45AEF3E45877D369884ED998A3505D1AD180BFD0E9F`, `CompilerIncludes: Passed`).

| Suite | Status | Passed / Total | Duration (ms) |
| --- | --- | --- | --- |
| `AssetFormatTests` | Passed | 32 / 32 | 57 |
| `RenderCoreTests` | Passed | 22 / 22 | 111 |
| `RendererTests` | Passed | 19 / 19 | 63 |
| `WorldTests` | Passed | 62 / 62 | 71 |
| `SceneFrameworkTests` | Passed | 28 / 28 | 756 |
| `GameFrameworkTests` | Passed | 227 / 227 | 47540 |
| `WorldLevelToolTests` | Passed | 31 / 31 | 4767 |
| `RuntimeTests` | Passed | 152 / 152 | 2122 |
| `GameFrameworkPublicContract` | Passed | 0 / 0 (compile) | 36 |
| `PublicContract` | Passed | 0 / 0 (compile) | 24 |

### 2. Dual-Compiler Public Access Contracts (`T034` / `T043`)
Command: `Tests/Validation/verify-object-access-contracts.ps1 -Platform All -OutputDirectory Saved/Validation/015/us2/t043-public-contracts`
Result: **`Passed`** (`118` cases on both Windows MSVC and Android Clang).
- `gameplay-mesh-slot-authoring.cpp` (`ExpectedFailure: False`): Windows `Passed` (`exit 0`), Android `Passed` (`exit 0`).
- `gameplay-invalid-mesh-slot-access.cpp` (`ExpectedFailure: True`): Windows `Passed` (`exit 2`), Android `Passed` (`exit 1`).

### 3. Android Clang Arm64 Build (`T043`)
Command: `Scripts/Build/Android/BuildJetEngineAndroid.ps1 -RepositoryRoot . -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming` (log: `Saved/Validation/015/us2/t043-android-build.log`).
Result: **`Android Debug APK build passed`** (`BUILD SUCCESSFUL in 16s`, `ApkBytes: 11628700`); compiled native targets include `RenderCoreTests`, `RendererTests` (with `MeshSelectionMutationTests.cpp`), `SceneFrameworkTests`, `GameFrameworkTests` (`21499800` bytes), and `GameFrameworkPublicContractCompile`.
- Status of Android device execution: `Deferred` to US6 (`T094`/`T096`).
- Full model-origin integration (`ModelDocument` / `.jetmodel` loader): `Deferred` to US4/US6 as scoped in `T043` (`MeshSlotOverrideTests` exercises the validated `ModelNode` baseline hook).
