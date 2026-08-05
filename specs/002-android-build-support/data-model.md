# Phase 1 Data Model: Minimal Android Sandbox Build

## Purpose

This feature has no database or persistent gameplay data. Its “data model” is the set of authored build descriptors, generated-package facts, platform-surface lifetime values, runtime-session state, and validation evidence that must remain consistent across build and execution.

## Entity overview

```text
AndroidBuildTarget
  ├── generates → GeneratedAndroidBuildGraph
  ├── compiles  → NativeApplicationLibrary
  ├── compiles  → ShaderAssetSet
  └── packages  → AndroidApplicationPackage

AndroidApplicationPackage
  ├── declares → ActivityBinding
  ├── contains → NativeApplicationLibrary
  ├── contains → ShaderAssetSet
  └── is checked against → DeviceCapabilitySnapshot

JetEngineAppSession
  ├── owns → EngineRuntimeSession
  └── coordinates → FoundationSurfaceBinding

ValidationRun
  ├── records → AndroidApplicationPackage
  ├── records → DeviceCapabilitySnapshot
  └── observes → JetEngineAppSession transitions
```

## Entity: `AndroidBuildTarget`

The authored, reviewable description of the one supported Android target.

| Field | Type | Required value/rule |
|---|---|---|
| `Name` | string | `JetEngineSandbox` |
| `Configuration` | enum | `Debug` or `Release` |
| `BuildSystem` | enum | `GradleExternalNativeBuildCMake` only |
| `CMakeVersion` | string | `3.22.1` |
| `CMakeGenerator` | enum | SDK-bundled `Ninja` |
| `NativeAbi` | string | `arm64-v8a` |
| `Renderer` | enum | `Vulkan` |
| `MinimumApi` | integer | `31` |
| `TargetApi` | integer | `31` |
| `CompileApi` | integer | `31` |
| `NdkRevision` | string | `21.4.7075529` |
| `FoundationCommit` | SHA-1 | `7443530ef7e888771f307de74b7872becfd64450` |
| `NativeLibraryName` | string | `ForgeGame` (`libForgeGame.so`) |
| `ApplicationId` | derived string | Debug: `com.jetengine.sandbox.debug`; Release: `com.jetengine.sandbox` |
| `ActivityClass` | string | `com.forge.unittest.ForgeBaseActivity` |
| `EngineSources` | ordered paths | Existing Core, Framework, EngineRuntime, ForgeBackend, Launcher/FoundationHost sources |
| `ProjectSources` | ordered paths | Existing Sandbox sources |
| `ShaderSources` | ordered paths | Existing Sandbox Triangle FSL sources only |
| `OutputApk` | derived path | `Binaries/Android/arm64-v8a/<Configuration>/JetEngineSandbox.apk` |

### Validation rules

1. The target is invalid if any API value is below 31.
2. The target is invalid if any ABI other than `arm64-v8a` is emitted.
3. The target is invalid if the pinned foundation revision differs from the checked-out submodule revision.
4. The target is invalid if it includes `FoundationGuidCompatibility.cpp`, because that is a Windows/D3D12 compatibility source.
5. The target is invalid if it includes The Forge example application source, sample Art, automation inputs, or ReloadServer steps.
6. Authored paths must be repository-relative; generated paths must resolve below `Build/Android`, `Intermediate/Android`, or `Binaries/Android`.
7. The target is invalid if it requires Visual Studio, MSBuild, or AGDE, or emits a generated `.sln`/`.vcxproj` graph.
8. Debug alone includes Android Vulkan present diagnostics, the raw-present debug property, Swappy wrappers, structured lifecycle records, and thread validation.
9. Release is invalid if any Debug-only diagnostic source, wrapper option, property hook, structured marker string, thread validation, runtime diagnostic capture, or automation define is compiled/linked.

## Entity: `GeneratedAndroidBuildGraph`

The deterministic output of `GenerateJetEngineAndroidProject.ps1`.

| Field | Type | Meaning |
|---|---|---|
| `TopLevelCMakePath` | generated path | `Build/Android/CMakeLists.txt` |
| `CMakeFragmentRoot` | generated path | `Build/Android/generated` |
| `Configuration` | enum | `Debug` or `Release`, selected by the Gradle variant/CMake build type |
| `NativeAbi` | enum | `arm64-v8a` |
| `FoundationTargets` | ordered set | Ozz Base/Animation, Android OS, and Vulkan Renderer static CMake targets derived from pinned foundation source definitions |
| `JetEngineTargets` | ordered set | Core, GameFramework, EngineRuntime, ForgeBackend, Sandbox, and application/launcher targets |
| `ApplicationTarget` | target id | Shared CMake target `ForgeGame` containing the existing `JetEngineApp` |
| `PackagingRoot` | generated path | `Intermediate/Android/Packaging` |
| `ExternalNativeBuildRoot` | generated path | `Intermediate/Android/Packaging/app/.cxx` |
| `ShaderOutputRoot` | generated path | `Intermediate/Android/CompiledShaders` |
| `StagingRoot` | generated path | `Intermediate/Android/Staging` |
| `MaterialFingerprint` | derived hash/list | Optional deterministic comparison of authored-input-derived project/package content |

### Required dependency order

```text
FoundationOzzBase → FoundationOzzAnimation ───────────────┐
FoundationOSAndroid ──────────────────────────────────────┤
FoundationRendererAndroid ────────────────────────────────┤
JetEngineCore → GameFramework → JetEngineRuntime ─────────┤
JetEngineCore → ForgeBackend ─────────────────────────────┤
GameFramework + JetEngineRuntime + ForgeBackend → Sandbox ┤
Sandbox + existing JetEngineApp + native-app-glue ────────┤→ ForgeGame.so → Gradle package
Triangle Android shaders → generated asset staging ───────┘
```

### Invariants

- Exactly one application project owns `DEFINE_APPLICATION_MAIN` through the existing `JetEngineApp.cpp` source.
- Exactly one native application library is packaged for the target ABI.
- Android generation never writes into the foundation submodule.
- ReloadServer is not a graph node or post-build dependency.
- The Gradle module links to exactly one top-level CMake script, targets only `ForgeGame`, and filters to `arm64-v8a`.
- Repeating generation from identical authored inputs produces materially equivalent CMake, Gradle-overlay, and staging instructions.
- Configuration-specific source and link blocks include the Android Vulkan present diagnostic translation unit and Swappy wrapper options only when `CMAKE_BUILD_TYPE` is `Debug`.

## Entity: `NativeApplicationLibrary`

The native shared library loaded by `ForgeBaseActivity`.

| Field | Type | Required value/rule |
|---|---|---|
| `Soname/FileName` | string | `libForgeGame.so` |
| `Abi` | string | `arm64-v8a` |
| `EntrySymbolPath` | conceptual | `ANativeActivity_onCreate → android_main` through native-app-glue |
| `ApplicationFactory` | conceptual | Existing `DEFINE_APPLICATION_MAIN(JetEngineApp)` |
| `LinkedFoundation` | set | Android OS + Vulkan Renderer + foundation dependencies required by them |
| `LinkedJetEngineModules` | set | Current module graph needed by Sandbox |
| `RuntimeLibraries` | set | Required shared C/C++/foundation runtime libraries only |

### Invariants

- No second JetEngine Android entry source exists.
- No Java/JNI method constructs the engine or Sandbox directly.
- Public JetEngine symbols do not expose `ANativeActivity`, `ANativeWindow`, The Forge `IApp`, or Vulkan types.

## Entity: `ShaderAssetSet`

The Vulkan binaries produced from the existing Sandbox triangle shader inputs.

| Field | Type | Meaning |
|---|---|---|
| `SourceRoot` | authored path | `Projects/Sandbox/Content/Shaders/Triangle` |
| `CompilerLanguage` | enum | `ANDROID_VULKAN` |
| `BinaryRoot` | generated path | Package asset subtree beneath `CompiledShaders/` |
| `RequiredStages` | set | The stages used by the current triangle program (vertex and fragment) |
| `OtherSampleShaders` | set | Must be empty |

### Validation rules

- Every shader file selected by the current triangle program has an Android Vulkan output.
- No shader source is copied into the APK merely to compensate for a missing compiled binary.
- Package inspection fails if the expected compiled shader subtree is absent or empty.

## Entity: `AndroidApplicationPackage`

The final development APK handed to a user/device.

| Field | Type | Required value/rule |
|---|---|---|
| `Path` | generated path | `Binaries/Android/arm64-v8a/<Configuration>/JetEngineSandbox.apk` |
| `ApplicationId` | string | Debug: `com.jetengine.sandbox.debug`; Release: `com.jetengine.sandbox` |
| `VersionMode` | enum | Debug/development or optimized Release/local-validation |
| `SigningMode` | enum | Standard local Android debug-key signing only; never production/store signing |
| `MinSdk` | integer | 31 |
| `TargetSdk` | integer | 31 |
| `CompileSdk` | integer | 31 at build time |
| `Activity` | `ActivityBinding` | Exactly one launcher Activity binding to upstream `ForgeBaseActivity` |
| `NativeLibraries` | path set | Includes `lib/arm64-v8a/libForgeGame.so` and only required runtime libraries |
| `Assets` | path set | GPU data, `PathStatement.txt`, compiled triangle shaders, required minimal runtime assets |
| `Permissions` | set | Minimal; excludes sample ReloadServer/network permissions unless a proven foundation requirement exists |

### Positive package assertions

- Manifest declares API 31 minimum.
- Manifest exposes the launcher component `com.forge.unittest.ForgeBaseActivity` under the configuration identity (`com.jetengine.sandbox.debug` for Debug or `com.jetengine.sandbox` for Release).
- Native library metadata and packaged file agree on `ForgeGame`/`libForgeGame.so`.
- `lib/arm64-v8a/libForgeGame.so` exists.
- JetEngine `PathStatement.txt`, expected GPU data, and non-empty compiled triangle shader outputs exist.

### Negative package assertions

- No x86, x86_64, or armeabi-v7a native directory.
- No The Forge sample Art tree.
- No unrelated The Forge example shaders/application assets.
- No automation input/output bundle.
- No ReloadServer binary, configuration, or manifest network permission added solely for reload.
- No JetEngine-authored Java/Kotlin Activity or game/engine logic.
- Release native library contains none of `JetEngineVulkanPresent`, `debug.jetengine.present_mode`, `JetEngineLifecycle`, or Swappy wrapper diagnostic entry points; Debug contains the expected markers for validation.

## Entity: `ActivityBinding`

The generated manifest/Gradle relationship between Android and the native application.

| Field | Type | Required value/rule |
|---|---|---|
| `ApplicationId` | string | Debug: `com.jetengine.sandbox.debug`; Release: `com.jetengine.sandbox` |
| `JavaPackage` | string | `com.forge.unittest` retained for foundation JNI compatibility |
| `ClassName` | string | `com.forge.unittest.ForgeBaseActivity` |
| `BaseClass` | string | `android.app.NativeActivity` through the foundation class |
| `NativeLibraryMetadata` | string | `ForgeGame` |
| `IntentAction` | string | `android.intent.action.MAIN` |
| `IntentCategory` | string | `android.intent.category.LAUNCHER` |
| `Orientation` | enum | Landscape, matching current foundation/game presentation expectation |
| `Exported` | boolean | `true`, required for a launcher Activity on API 31 |
| `PaddleboatJavaBridge` | dependency | `androidx.games:games-controller:2.0.1` supplies `GameControllerManager` |
| `PrefabEnabled` | boolean | `false`; generated CMake owns native AGDK linkage |

### Invariants

- The Activity is copied from the pinned foundation as generated input, not edited in the submodule and not reimplemented in JetEngine.
- JNI package compatibility remains `com.forge.unittest` even though the install application id is JetEngine-owned.
- The Activity performs platform bootstrapping only; it does not own `JetEngineApp` or Sandbox state.
- The upstream native input initialization may call the packaged Paddleboat Java
  bridge; this dependency is bootstrap support and does not add JetEngine-authored
  Java/Kotlin lifecycle or game logic.

## Entity: `FoundationSurfaceBinding`

The non-owning association between one Forge graphics device and the platform presentation window used by the next/current render surface.

| Field | Type | Meaning |
|---|---|---|
| `DeviceIdentity` | engine object reference | One live ForgeBackend graphics device |
| `NativeWindowValue` | `std::uintptr_t` | Copied non-zero value supplied by private FoundationHost |
| `PlatformKind` | compile-time enum | Windows or Android; never supplied through public runtime data |
| `BindingState` | enum | `Unbound`, `Bound`, `SurfaceLoaded` |
| `SurfaceGeneration` | unsigned integer | Monotonic host-owned generation for diagnostics/testing |
| `OwningThread` | thread identity | Same thread that owns runtime/render lifecycle |

### State transitions

| Current | Operation | Preconditions | Next | Effect |
|---|---|---|---|---|
| `Unbound` | `Bind(nonZeroWindow)` | Device initialized; owner thread; no surface loaded | `Bound` | Copy window value; do not acquire ownership |
| `Bound` | `LoadRenderSurface` | Window still valid; surface description valid | `SurfaceLoaded` | Construct platform handle and create swapchain/render targets |
| `SurfaceLoaded` | `UnloadRenderSurface` | Owner thread | `Bound` | Destroy all resources that may reference the window |
| `Bound` | `Clear` | No surface resources remain | `Unbound` | Zero the copied value |

### Invalid transitions

- `Unbound → LoadRenderSurface`: fail with a named “window not bound” result.
- `SurfaceLoaded → Bind`: fail; window cannot be replaced while resources reference it.
- `SurfaceLoaded → Clear`: fail; unloading must occur first.
- `Bound → Bind` with a different handle: fail or require explicit clear first; silent replacement is forbidden.
- Any operation from a non-owning thread: fail under thread validation.

### Ownership rules

- The host/platform owns the native window and its lifetime.
- ForgeBackend stores no Java global reference and performs no `ANativeWindow_acquire` in this MVP.
- The copied value is usable only between successful bind and clear, and only while the foundation callback guarantees window validity.
- Android/native pointer interpretation exists only inside ForgeBackend private implementation.

## Entity: `EngineRuntimeSession`

The process-lifetime initialized engine/game/world state that can outlive an Android presentation surface.

| Field | Type | Meaning |
|---|---|---|
| `RuntimeState` | enum | `Constructed`, `Initialized`, `Running`, `ShuttingDown`, `Terminated` |
| `GameInstance` | owned object | Sandbox game/session; created once after initialization |
| `WorldIdentity` | stable diagnostic identity | Must remain stable over `SurfaceRecreated` unload/load |
| `ActiveSurfaceGeneration` | optional integer | Generation currently loaded while `Running` |
| `ShutdownStarted` | boolean | Becomes true only for final shutdown |

### Relevant transitions

```text
Constructed
   └─ Initialize ───────────────→ Initialized
Initialized
   └─ LoadSurface ──────────────→ Running
Running
   ├─ Unload(SurfaceRecreated) ─→ Initialized   # world/session preserved
   ├─ Unload(Resize) ───────────→ Initialized   # world/session preserved
   └─ BeginShutdown ────────────→ ShuttingDown
Initialized
   └─ BeginShutdown ────────────→ ShuttingDown
ShuttingDown
   └─ FinalizeShutdown ─────────→ Terminated
```

### Invariants

- `SurfaceRecreated` never sets `ShutdownStarted`.
- Game/world ownership survives `Running → Initialized → Running` caused by `SurfaceRecreated`.
- `FinalizeShutdown` is safe when no render surface is loaded and remains idempotent.
- No Update/Draw call reaches the runtime unless it is `Running` with an active surface generation.

## Entity: `JetEngineAppSession`

The private FoundationHost coordinator that maps The Forge callbacks to `EngineRuntimeSession` and `FoundationSurfaceBinding`.

| Field | Type | Meaning |
|---|---|---|
| `Initialized` | boolean | One-time app/runtime initialization succeeded |
| `HasEverLoadedSurface` | boolean | Distinguishes initial load from recreation |
| `SurfaceLoaded` | boolean | Current binding has active surface resources |
| `SurfaceGeneration` | unsigned integer | Increments for each successful surface load |
| `GraphicsDevice` | owned engine interface | Created once without a native window |
| `Runtime` | owned `EngineRuntimeSession` | Created/initialized once |
| `LastFailure` | optional result | Named stage/code/message for logcat and safe cleanup |

### Callback mapping

| Foundation callback/event | Host action | Runtime result |
|---|---|---|
| `Init()` | Create device without window; create and initialize runtime | `Constructed → Initialized` |
| first `Load(RELOAD_TYPE_ALL)` | Bind current window; load with `InitialLoad` | `Initialized → Running` |
| `Update/Draw` while active | Delegate | Remains `Running` |
| Android `Unload(RELOAD_TYPE_ALL)` / `APP_CMD_TERM_WINDOW` | Unload with `SurfaceRecreated`; clear binding | `Running → Initialized` |
| later `Load(RELOAD_TYPE_ALL)` | Bind new current window; load with `SurfaceRecreated` | `Initialized → Running` |
| resize reload | Unload/load with `Resize` and binding rules | Session preserved |
| pause/lost focus | Foundation stops/limits callbacks; host does not synthesize updates | No ownership change |
| final `Exit()` | Finalize shutdown; clear residual binding; release owned objects | `Initialized/Running → Terminated` |

### Failure transitions

- Initialization failure: record stage, log, release partially initialized objects through idempotent cleanup, return failure to foundation.
- Bind failure: do not call runtime surface load; keep session initialized; log generation and reason.
- Surface-load failure: invoke any required partial graphics cleanup, clear binding, keep or terminate session according to the existing fatal-host policy, and never enter `SurfaceLoaded=true`.
- Final cleanup after any failure: safe if called more than once.

## Entity: `DeviceCapabilitySnapshot`

Read-only facts collected by the Android validation script before install/launch.

| Field | Source | Acceptance rule |
|---|---|---|
| `AdbSerial` | `adb devices` | Exactly selected/authorized target |
| `ConnectionState` | `adb devices` | `device`, not `offline`/`unauthorized` |
| `ApiLevel` | `getprop ro.build.version.sdk` | Integer ≥ 31 |
| `AbiList` | `getprop ro.product.cpu.abilist` | Contains `arm64-v8a` |
| `VulkanVersion` | decoded `android.hardware.vulkan.version` feature or runtime log | Known versions must be Vulkan 1.1 or newer; an unreported/undecodable value is `Unknown`, not an automatic rejection |
| `DeviceModel` | `getprop ro.product.model` | Informational, non-empty |
| `AndroidRelease` | `getprop ro.build.version.release` | Informational |

### Validation behavior

- Build/package inspection does not require a connected device.
- Device smoke fails early with a named capability mismatch before installation where the capability is observable.
- The validator decodes Android's packed Vulkan feature integer when present. A known value below Vulkan 1.1 is rejected before launch. If the feature is absent or cannot be decoded reliably, the value remains `Unknown`, launch may proceed, and the named runtime Vulkan initialization/presentation result is authoritative.
- Offline, unauthorized, ambiguous multi-device selection, storage failure, and connection loss use distinct validation stages rather than a generic install error.

## Entity: `ValidationRun`

The repeatable evidence set for one implementation revision.

| Field | Type | Required evidence |
|---|---|---|
| `SourceRevision` | Git revision/worktree id | Identifies tested implementation |
| `PrerequisiteResult` | result set | All build prerequisites satisfied |
| `GenerationResult` | result | Android CMake/Gradle/package inputs generated successfully and repeatably, with no Visual Studio project output |
| `BuildResult` | result + duration | Debug and Release APKs produced through the same generated graph; Debug from empty repository-generated Android roots with external dependency caches warm remains the ≤ 10-minute performance measurement |
| `PackageAssertions` | result set | API, ABI, Activity, native library, assets, identity, signing/installability, and configuration-specific diagnostic presence/absence checks pass |
| `Device` | `DeviceCapabilitySnapshot` | Meets API/ABI/Vulkan target |
| `LaunchAttempts` | list of 3 | Each clean uninstall/install/launch succeeds; triangle visible ≤ 8 seconds |
| `ResumeAttempt` | record | Bounded background/escalation attempts ending in the exact foundation `the-forge-app` / `term window` marker correlated with native-surface recreation in the same process; triangle visible ≤ 5 seconds after the successful resume |
| `SurfaceRecreationResult` | enum | `Pass`, `Fail`, or `Inconclusive`; only `Pass` satisfies Android lifecycle acceptance |
| `LifecycleLogs` | captured log text/path | Single-line `JetEngineLifecycle ` + schema-1 JSON using the contract's closed stage/reason/outcome vocabulary and canonical init/load/present/unload/reload/shutdown ordering, with session/surface/world identities and no fatal failure |
| `VisualResult` | manual enum | `Pass` only after operator observes correct triangle |
| `WindowsRegression` | result set | Existing Windows build and lifecycle validation pass without Android prerequisites |

### Completion rule

A `ValidationRun` is successful only when all automated results pass, `SurfaceRecreationResult` is `Pass`, and the manual visual result is `Pass`. The pinned foundation logcat pair `the-forge-app` / `term window` is the observable representation of `APP_CMD_TERM_WINDOW`; failure to observe that marker followed by the correlated `SurfaceRecreated → later surface generation` sequence after bounded escalation is `Inconclusive`, not success. Successful Android evidence cannot compensate for a failed Windows regression, and successful Windows evidence cannot compensate for a package/device failure.

## Cross-entity invariants

1. `AndroidBuildTarget.MinimumApi == AndroidApplicationPackage.MinSdk == 31`.
2. `AndroidBuildTarget.NativeAbi` must appear in both the generated graph and APK library path, and must be accepted by the device snapshot.
3. `AndroidBuildTarget.ActivityClass == AndroidApplicationPackage.Activity.ClassName`.
4. `NativeApplicationLibrary.FileName` must match Activity native-library metadata.
5. A `JetEngineAppSession` may have at most one active `FoundationSurfaceBinding` and one active surface generation.
6. `SurfaceRecreated` changes surface generation but not `EngineRuntimeSession.WorldIdentity`.
7. Final `Exit()` terminates the runtime regardless of whether a surface is currently bound/loaded.
8. No generated entity is a required checked-in source file.
9. Android native compilation requires SDK CMake/Ninja/NDK but never Visual Studio, MSBuild, or AGDE.
10. Release configuration and package contain no JetEngine investigation-only logging/instrumentation, while Debug retains the evidence required by device validators.
