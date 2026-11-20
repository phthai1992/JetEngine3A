# Feature 015 — Two-Consumer Model Gate Evidence (T058–T060)

Status: **Passed Two-Consumer Gate** (prior to shared `ModelDocument` / `PreparedModelStore` authoring in `T061`–`T072`).

## 1. Two Implemented Project Consumers

| Attribute | Sandbox Consumer (`T058`) | ContentValidation Consumer (`T059`) |
| --- | --- | --- |
| Implementation | `Projects/Sandbox/Source/Sandbox/Private/SandboxModelPrototype.cpp` | `Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationModelPrototype.cpp` |
| Opt-in Entry | `Sandbox::CreateSandboxModelPrototypeApplication(...)` | `ContentValidation::CreateContentValidationModelPrototypeApplication(...)` |
| Native Proof | `T058 Sandbox opt-in four-part house model prototype executes end-to-end with instance isolation` (`SandboxComponentTests.cpp`) | `T059 ContentValidation opt-in four-part assembly model prototype executes end-to-end with chained hierarchy` (`ContentValidationComponentTests.cpp`) |
| Model Graph | 4 parts (`pivot` root `SceneComponent` + `shell`/`roof` parented to `pivot`, `porch` parented directly to `@root`) | Chained 4 parts (`pivot` root `SceneComponent` -> `mast` -> `beacon` + `panel`) |
| Resource Indices | Legacy meshes `[0, 1]`, materials `[0, 1, 2]`, instance alt `[3]` | Different meshes `[2, 3]`, materials `[3, 4, 5]`, instance override `[1]` |
| Initial Visibility | All 3 visible (`shell`, `roof`, `porch`) | `mast` & `panel` visible, `beacon` starts hidden (`visible = false`), toggled visible at runtime |
| Extra Behavior | Pure visual/scene nodes | Attaches `ValidationLifetimeComponent` (`"timer"`, `updateEnabled = true`) post-composition only on instance 0 |
| Observed Logs | `event=setup;instances=3;nodesPerModel=4`, `event=verified;meshes=2;materials=4;tuples=4;components=19`, `event=done;meshes=2;materials=4;components=14;native=25440` | `event=setup;instances=3;nodesPerModel=4;chainedParent=mast`, `event=verified;meshes=3;materials=5;tuples=5;components=20`, `event=done;meshes=3;materials=5;components=15;native=25600` |

## 2. Varied vs Shared Responsibilities (Extraction Basis)

### What genuinely varies per project / consumer
- **Gameplay behavior components**: e.g. `ContentValidation`'s `ValidationLifetimeComponent` (or later `Sandbox` gameplay logic) attaches during/after composition via `PlayGame` / subclass hooks rather than being hardcoded inside cooked model recipes.
- **Asset choices & per-instance mutations**: different projects select distinct meshes, materials, overrides (`porch` alt material / `roof` hide in `Sandbox`; `panel` override / `beacon` reveal / `pivot` offset in `ContentValidation`), and instance counts/lifetimes.
- **Hierarchy depth & visibility policies**: mixed `@root` + child pivot (`Sandbox`) vs multi-hop `pivot -> mast -> beacon` with hidden-at-spawn members (`ContentValidation`).

### What is demonstrably identical and belongs in the shared engine/framework layer (`T061`–`T072`)
1. **Immutable prepared model graph (`ModelDocument` / `PreparedModelStore`)**: ordered named nodes (`1..63` explicit + implicit `@root`), finite binary32 local transforms, acyclic parent indices, mesh/override baseline references, and sorted direct `DEPS` verified at cook/Asset validation without decoding or constructing per instance.
2. **One-owner / multi-component atomic admission**: reserving 1 root + N expanded model components + bounded native bytes before invoking constructors, rolling back cleanly when limits reject or any node fails.
3. **Separate mutable per-instance visual state**: applying material overrides (legacy virtual `"default"` slot or named sections), transform updates, and visibility toggles on the spawned `StaticMeshComponent` instances without mutating the shared model definition or leaking into sibling instances.
4. **Refcount/residency stability across partial destruction**: destroying one model instance (`houses_[2]` / `assemblies_[2]`) drops only its components and instance overrides while keeping shared mesh/material resources resident for surviving siblings.

## 3. Verification Runs (`T060`)

| Check | Command / Path | Result |
| --- | --- | --- |
| Windows Focused `CombinedTests` | `Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -SuiteIds @('CombinedTests') -OutputDirectory Saved/Validation/015/us4/t060-win4` | **Passed** (`235107 ms`, `225/225 tests passed`, `CompilerIncludes: Passed`) |
| Module Dependency Audit | `Tests/Architecture/verify-module-dependencies.ps1 -RepositoryRoot .` (`Saved/Validation/015/us4/t060-deps.log`) | **Passed** (`Modules: 18`, `Targets: 43`, `NativeSuites: 26`, `Files: 381`, `Includes: 1989`) |
| Android Debug APK (`Sandbox`) | `Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming` (`Saved/Validation/015/us4/t060-android-both.log`) | **Passed** (`ApkBytes: 11690140`, `JetEngineTestsBytes: 25999328`) |
| Android Debug APK (`ContentValidation`) | `Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project ContentValidation -CompositionProfile LevelStreaming` (`Saved/Validation/015/us4/t060-android-both.log`) | **Passed** (`ApkBytes: 11699268`) |

Prior iterative diagnostic failures are preserved untouched under `Saved/Validation/015/us4/t060-win`, `t060-win2`, `t060-win3`.
