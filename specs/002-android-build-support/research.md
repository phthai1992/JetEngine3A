# Phase 0 Research: Minimal Android Sandbox Build

## Scope of research

This research resolves the implementation choices needed to add the supported Android path to the current JetEngine repository. The authoritative compatibility baseline is the pinned The Forge submodule at commit `7443530ef7e888771f307de74b7872becfd64450`, not the latest upstream project. The target is Debug plus optimized Release APKs for Android 12/API 31 or newer, ARM64, and Vulkan 1.1, while keeping the existing Windows path intact and keeping investigation instrumentation out of Release.

No open research question remains.

## Decision 1: Use Gradle externalNativeBuild with a generated CMake/NDK graph

**Decision**: Use the pinned Gradle 7.4 wrapper and Android Gradle Plugin 7.3.0 as the Android build/package entry point. Link the application module to exactly one generated top-level CMake graph through `externalNativeBuild`. SDK CMake `3.22.1` and its bundled Ninja invoke NDK r21e (`21.4.7075529`) to build the pinned foundation OS/Renderer/Ozz targets, JetEngine modules, and the shared `ForgeGame` application library. The generator derives foundation source selection from the pinned upstream project definitions and emits all CMake/Gradle project files under generated roots; it never edits the submodule.

**Rationale**:

- Android documents CMake as an official NDK build system and Android Gradle Plugin as the supported integration that invokes the native build and packages shared libraries into the application.
- Gradle can select one CMake target, one ABI, one build type, and an exact SDK CMake version, which directly matches the MVP envelope.
- The generated graph can preserve the pinned foundation's source selection, defines, native-app-glue entry link, Vulkan FSL path, prebuilt AGDK libraries, and packaging scaffold while keeping those compatibility details reviewable.
- Removing Visual Studio/AGDE from Android compilation avoids a host-policy blocker on the unsigned AGDE MSBuild task assembly and removes an unnecessary prerequisite from the Android path.
- Compatibility remains governed by the pinned submodule, NDK r21e, and foundation-pinned Gradle/AGP versions; the build-system translation is generated and verified rather than committed as hand-maintained project output.

**Alternatives considered**:

- **Retain Visual Studio/MSBuild with AGDE**: rejected after the installed AGDE task assembly was blocked by Windows Smart App Control. It also adds Visual Studio-specific coupling that Android's supported Gradle/CMake/NDK path does not require.
- **Use ndk-build instead of CMake**: rejected because the JetEngine/foundation dependency graph and per-target public/private settings are clearer and easier to validate as generated CMake targets.
- **Invoke Clang directly from PowerShell**: rejected because it would reproduce NDK toolchain, ABI, STL, dependency, incremental-build, and Gradle packaging integration that official CMake support already provides.
- **Copy an entire The Forge example solution**: rejected because examples bring sample application code, Art, unrelated shaders, automation, and reload behavior that the feature explicitly excludes.
- **Upgrade the The Forge submodule/toolchain first**: rejected because it couples Android enablement to a broad dependency upgrade and changes the compatibility baseline.

## Decision 2: Use Debug and Release configurations with API 31 throughout

**Decision**: The Android package uses `minSdkVersion 31`, `targetSdkVersion 31`, and `compileSdkVersion 31`. The only native ABI is `arm64-v8a`; the only renderer is Vulkan. The authored configurations are Debug and Release. Release is optimized and non-debuggable but is signed with the standard local Android debug keystore for installability; it is not production/store signing.

**Rationale**:

- The requirement is Android 12 or newer; API 31 is the exact Android 12 baseline.
- Using the same API level for minimum, target, and compile settings makes the initial support envelope explicit and removes accidental Android 11 compatibility claims.
- The Forge path being reused already supports ARM64 and Vulkan 1.1.
- One ABI and two conventional configurations keep the build/package surface bounded while allowing optimized-code validation.
- A configuration-aware generated graph can prove that investigation-only sources, linker wrapping, property hooks, and structured debug logs are absent from Release rather than merely disabled at runtime.
- Android 11 exclusion can be verified deterministically from the APK manifest without requiring an older test device.

**Alternatives considered**:

- **Retain The Forge's older minimum SDK while documenting Android 12 as tested**: rejected because it would make unsupported devices installable and contradict the product contract.
- **Use a current compile/target SDK while keeping min 31**: deferred. It may be required for future store distribution, but store compliance is outside this local-validation feature and would expand the pinned-toolchain compatibility work.
- **Add x86_64/emulator support**: rejected because the stated target is a physical ARM64 Vulkan device.
- **Add production signing/AAB together with Release**: rejected because keys, store policy, bundle delivery, and credential lifecycle are independent release-engineering concerns. Local debug-key signing is sufficient to install and inspect the optimized APK.

## Decision 3: Reuse `ForgeBaseActivity`; do not create a JetEngine Activity

**Decision**: Copy and package the foundation-provided `com.forge.unittest.ForgeBaseActivity` unchanged as a generated packaging input. Declare it explicitly in the JetEngine manifest. Do not add a Java/Kotlin subclass, Java-side game logic, or a new JNI namespace.

**Rationale**:

- `ForgeBaseActivity` already derives from `NativeActivity`, loads the native library, applies immersive behavior, and supplies the JNI callbacks expected by the pinned foundation.
- The pinned The Forge headers hard-code JNI symbol names under the `com.forge.unittest` package. Reusing the Activity avoids a JNI rename/refactor that has no value for the minimum renderer proof.
- Engine and Sandbox ownership remains native C++; Java is only platform bootstrapping supplied by the foundation.
- The user explicitly chose no Activity inheritance/customization for the MVP.

**Alternatives considered**:

- **Create `JetEngineActivity extends ForgeBaseActivity`**: rejected because it adds no required behavior and changes Java/JNI/package considerations.
- **Create a direct `NativeActivity` manifest with no Java class**: rejected because the pinned foundation expects services implemented by `ForgeBaseActivity`; bypassing it would be a fork of the foundation's supported Android host.
- **Rename the Activity/JNI package to `com.jetengine`**: deferred as a future foundation-integration cleanup, not required to render the Sandbox triangle.

## Decision 4: Keep `JetEngineApp` as the sole engine-owned application and entry owner

**Decision**: Continue compiling the existing `JetEngineApp` source with the single `DEFINE_APPLICATION_MAIN(JetEngineApp)` ownership site. On Android the foundation path is:

```text
Android launcher
  → com.forge.unittest.ForgeBaseActivity
  → NativeActivity / System.loadLibrary("ForgeGame")
  → ANativeActivity_onCreate
  → android_native_app_glue
  → android_main(android_app*)
  → The Forge AndroidMain(..., IApp*)
  → JetEngineApp::Init/Load/Update/Draw/Unload/Exit
```

**Rationale**:

- The Forge's `DEFINE_APPLICATION_MAIN` macro already emits the Android native entry and constructs the `IApp` instance.
- The current Launcher/FoundationHost owns the only application composition point, which is consistent with ADR-0004's ownership model even though a new Android-specific ADR is required.
- Reusing `JetEngineApp` proves that Android is an engine platform path rather than a separate example application.
- Android does not provide desktop command-line arguments through this macro (`argc = 0`, `argv = nullptr`); the MVP has no Android command-line requirement.

**Alternatives considered**:

- **Add an `AndroidMain.cpp` with a second engine application**: rejected because it duplicates entry ownership and would violate the single composition-root intent.
- **Use one of The Forge's example application classes**: rejected because it would not exercise the current Sandbox/EngineRuntime path.
- **Move composition into Java/JNI**: rejected because Java-side engine ownership is explicitly out of scope.

## Decision 5: Create the renderer without a window and bind the window just before surface load

**Decision**: Remove the native-window parameter from `CreateForgeGraphicsDevice`. Add a narrow engine-owned ForgeBackend binding contract consumed by the private Foundation host:

```cpp
std::unique_ptr<GraphicsRHI::IGraphicsDevice> CreateForgeGraphicsDevice();
Core::RuntimeResult BindForgeApplicationWindow(
    GraphicsRHI::IGraphicsDevice& device,
    std::uintptr_t nativeWindow);
Core::RuntimeResult ClearForgeApplicationWindow(
    GraphicsRHI::IGraphicsDevice& device);
```

Names may be refined during implementation, but the ownership and ordering contract is fixed. The backend converts the copied numeric value to `HWND` on Windows or `ANativeWindow*` on Android only inside its private implementation.

**Rationale**:

- The Forge Android host invokes `IApp::Init()` before `APP_CMD_INIT_WINDOW`; the current `JetEngineApp::Init()` therefore sees a null Android window.
- `IApp::Load()` runs only after a valid native window is available, making it the correct binding point.
- Keeping the conversion inside ForgeBackend preserves foundation isolation and avoids Android types in public Engine/Application/GraphicsRHI contracts.
- An explicit bind/clear protocol is testable and prevents an implicit dependency on a mutable The Forge global `pWindow`.
- Windows can use the same late-binding model without changing its externally observed lifecycle.

**Alternatives considered**:

- **Pass the window at graphics-device construction as today**: rejected because the Android window does not exist at that time.
- **Defer all EngineRuntime initialization to `Load()`**: rejected because it conflates process/session initialization with presentation-surface lifetime and complicates background/resume.
- **Add a native handle to `GraphicsRHI::RenderSurfaceDesc`**: rejected because it leaks platform/foundation details into a public cross-module RHI contract.
- **Read The Forge's global `pWindow` directly in ForgeBackend**: rejected because it creates implicit global coupling and weakens ordering/lifetime guarantees.

## Decision 6: Add `ReloadReason::SurfaceRecreated`

**Decision**: Add a platform-neutral `Application::ReloadReason::SurfaceRecreated`. It means the presentation surface is being destroyed/recreated while the process and runtime session stay alive. On Android, `Unload(RELOAD_TYPE_ALL)` caused by `APP_CMD_TERM_WINDOW` maps to `SurfaceRecreated`, not `Shutdown`; the later `Load(RELOAD_TYPE_ALL)` maps to `SurfaceRecreated` after the initial load. Final `Exit()` remains the only Android process-shutdown path.

**Rationale**:

- The Forge uses `RELOAD_TYPE_ALL` for both an Android surface loss and a desktop-style full reload, but the engine consequences differ.
- Current JetEngine maps `RELOAD_TYPE_ALL` to `Shutdown` and calls `BeginShutdown()`. That would destroy the Sandbox world when the app is merely backgrounded and leave no resumable runtime.
- EngineRuntime already supports non-shutdown surface unload: it returns from `Running` to `Initialized` while keeping the game/world alive, then loads again.
- A named reason is clearer and safer than overloading `RenderTargetChange`, and it documents the ownership difference for future platforms with replaceable native surfaces.
- `FinalizeShutdown()` is idempotent and can complete final shutdown even if the Android surface was already unloaded.

**Alternatives considered**:

- **Reuse `RenderTargetChange`**: rejected because surface destruction/recreation has a stronger lifetime implication and deserves explicit documentation/tests.
- **Treat every Android `RELOAD_TYPE_ALL` as shutdown and rebuild the entire runtime on resume**: rejected because it violates the required stable engine session and current runtime state model.
- **Infer shutdown from Android globals in EngineRuntime**: rejected because platform policy belongs in the private host, not the engine runtime.

## Decision 7: Preserve callback ordering and thread ownership from The Forge

**Decision**: All EngineRuntime initialization, surface binding, load/unload, update/draw, and shutdown calls remain on the The Forge application/runtime thread. `JetEngineApp` tracks whether one-time initialization completed, whether a surface is loaded, and the current surface generation. It performs no draw/update work unless the foundation invokes those callbacks while active and loaded.

**Rationale**:

- The Forge Android loop serializes `APP_CMD_*` lifecycle handling with the `IApp` callbacks.
- The current EngineRuntime and GraphicsRHI contracts are thread-affine; retaining the existing host thread prevents new synchronization requirements.
- Explicit host state allows duplicate/late callbacks to fail safely and makes final cleanup idempotent.

**Alternatives considered**:

- **Move rendering to a JetEngine-created Android thread**: rejected because it duplicates The Forge's loop and introduces surface/thread synchronization beyond the MVP.
- **Allow binding or unloading from the Java UI thread via JNI**: rejected because it breaks current engine thread ownership and adds Java-side engine logic.

## Decision 8: Use a JetEngine packaging overlay instead of editing the foundation

**Decision**: Copy the pinned The Forge Android packaging scaffold to `Intermediate/Android/Packaging`, then overwrite only JetEngine-authored `app/build.gradle` and `AndroidManifest.xml` inputs. The overlay sets API 31, Debug/Release identities and behavior, Activity, local debug-key signing, native/assets source sets, minimal permissions, NDK/CMake versions, ARM64 filtering, target `ForgeGame`, and the generated top-level CMake path. No file in `Engine/Foundation/TheForge` is modified.

**Rationale**:

- The pinned template has older compile/min defaults and example-oriented package settings.
- A deterministic overlay makes the Android 12 contract reviewable in JetEngine source while continuing to use the compatible wrapper and Java host.
- Keeping the Gradle workspace generated honors the repository's generated-output policy.
- A minimal manifest can avoid unrelated sample network/cleartext permissions when ReloadServer and automation are excluded.

**Alternatives considered**:

- **Patch the foundation's Gradle/manifest files in place**: rejected because submodule edits are brittle and violate dependency ownership.
- **Use the foundation template unchanged**: rejected because compile SDK, native-build linkage, sample permissions, package identity, and excluded behavior would remain implicit or inconsistent.
- **Author a completely independent Gradle wrapper/plugin setup**: rejected because it introduces an unnecessary second versioned Android toolchain surface.

## Decision 9: Separate external application identity from the foundation Activity package

**Decision**: Use base Gradle application id `com.jetengine.sandbox`; the Debug variant adds `.debug`, while Release keeps the base id. Keep the manifest/Java class package compatible with `com.forge.unittest.ForgeBaseActivity`, referenced by its fully qualified name. Use native library name `ForgeGame`/`libForgeGame.so` because the foundation entry path expects it.

**Rationale**:

- Android permits the installed application id to differ from the Java source package.
- This gives the Sandbox a JetEngine-owned install/uninstall/launch identity without renaming the foundation Activity or JNI callbacks.
- Retaining `ForgeGame` minimizes changes to the pinned foundation's native loading and packaging conventions.

**Alternatives considered**:

- **Install under the upstream example application id**: rejected because it can collide with The Forge samples and obscures package ownership.
- **Rename the native library and all related metadata**: deferred; it adds no functional value for the MVP and expands foundation-compatibility work.

## Decision 10: Stage an allow-listed minimal asset set

**Decision**: `StageAndroidRuntime.ps1` stages only required native libraries, The Forge Android GPU data under the expected runtime name, a JetEngine-owned `PathStatement.txt`, and the existing Sandbox triangle shaders compiled for Android Vulkan. It never copies The Forge example `Art`, example shaders, example application resources, automation content, screenshots, or ReloadServer artifacts.

**Rationale**:

- The current Windows path already uses a JetEngine-owned path statement and stages only required Sandbox content.
- An allow-list provides a stable negative guarantee against accidentally packaging large sample data.
- The existing triangle is the required proof; adding an upstream rendering example would duplicate application logic and assets.
- The APK can be inspected as a ZIP to enforce presence and absence rules.

**Alternatives considered**:

- **Copy The Forge `Art` to avoid missing-file risk**: rejected because the existing triangle should not depend on it and the feature explicitly excludes it.
- **Embed shader bytecode into C++**: rejected because it diverges from the engine's current FSL/runtime resource path.
- **Start ReloadServer for shader/resource iteration**: rejected because reload infrastructure is out of scope and adds network/host-process dependencies.

## Decision 11: Keep Android investigation diagnostics and structured lifecycle logging Debug-only

**Decision**: Android Debug builds keep thread validation but set `JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=0` and `JETENGINE_ENABLE_AUTOMATION=0`. Named lifecycle evidence is emitted through the foundation Android logging path and collected from logcat. Debug lifecycle records are independent of the disabled file sink and use one versioned single-line UTF-8 format: the literal prefix `JetEngineLifecycle ` followed by a compact JSON object containing `schema:1`, `stage`, `reason`, `outcome`, `sessionGeneration`, `surfaceGeneration`, and `worldId`. Debug also owns the temporary Vulkan present instrumentation, raw-present system property, and Swappy linker wrappers used to diagnose emulator/proxy behavior. Release defines `JETENGINE_RELEASE`/`NDEBUG`, disables thread/runtime diagnostics and automation, and does not compile or link any of those Debug-only paths or marker strings. File-based `Captures/Lifecycle` diagnostics remain a Windows Debug/Automation feature.

**Rationale**:

- The current diagnostics assume desktop-relative filesystem paths.
- Android scoped/app storage path design is unrelated to proving the renderer and would expand permissions/filesystem work.
- Logcat provides immediate, script-collectable diagnostics for initialization, surface load, presentation, unload, resume, and shutdown.
- Emitting the three lifecycle identities directly to logcat allows the device validator to prove that surface generation changes while process/session/world ownership stays stable, without enabling desktop-relative capture files.
- Disabling only the Debug file sink does not weaken Debug state/thread validation.
- Compile/link exclusion gives Release a verifiable negative guarantee and prevents a device property from changing Release presentation behavior.

**Alternatives considered**:

- **Port diagnostic captures to Android app storage now**: deferred until persistent Android diagnostics are a product requirement.
- **Enable the current relative paths unchanged**: rejected because behavior would be device/environment-dependent and could fail before rendering.
- **Keep present hooks compiled in Release but runtime-disabled**: rejected because it leaves wrapper symbols/property behavior and debug strings in the shipping-shaped binary.
- **Disable all Debug validation/logging**: rejected because named failure evidence is required for repeatable smoke validation.

## Decision 12: Combine automated package/lifecycle checks with manual visual acceptance

**Decision**: Automate prerequisite checks, generation, build, APK inspection, device capability checks, clean install, launch, log collection, background, and resume. Keep the final “triangle is visibly correct” assertion as a documented manual step repeated for three clean installation/launch attempts and one resume. The lifecycle acceptance must map the pinned foundation's exact logcat tag/message `the-forge-app` / `term window` to semantic `APP_CMD_TERM_WINDOW`, then observe the correlated `SurfaceRecreated` sequence and a later surface generation in the same process/session/world; the validator must not search for a literal callback-token message that the foundation does not emit. A bounded run that never causes surface replacement is `Inconclusive`, not success. Do not add screenshot capture/pixel analysis.

**Rationale**:

- The feature explicitly excludes unattended visual-capture automation.
- Build/package/lifecycle failures can still be detected deterministically from commands, package metadata, process state, and named logs.
- A short fixed manual checklist is sufficient for the initial physical-device graphics proof and avoids a fragile image-testing subsystem.
- The existing Windows automated lifecycle suite remains the broad regression gate.

**Alternatives considered**:

- **Automate `screencap` and pixel predicates**: rejected as outside the stated MVP and unreliable across display/color/device variations without a dedicated visual-test contract.
- **Rely only on manual installation/launch**: rejected because package structure, API/ABI declarations, and lifecycle log invariants are easy to automate and important for reproducibility.

## Decision 13: Keep Android opt-in and Windows independent

**Decision**: Android metadata and prerequisite probes live exclusively under `Scripts/Build/Android`. Windows generation/build/tests do not import Android manifests, read Android environment variables, or probe Android tools. Shared C++ changes compile on Windows through explicit platform guards and are validated by the existing Windows suite.

**Rationale**:

- Android support must not make the established Windows path dependent on SDK, NDK, CMake, Ninja, JDK, Gradle, or `adb`.
- Platform-local scripts make failures attributable and preserve the current contributor entry points.
- Windows compilation is a valuable guard for the foundation-neutral surface-binding API.

**Alternatives considered**:

- **Create one universal generator that always probes every platform**: rejected because it would impose optional platform tools on unrelated builds.
- **Fork shared engine sources for Android**: rejected because it creates behavioral drift and avoids testing the intended cross-platform contracts.

## Decision 14: Define stable generated output and validation locations

**Decision**: Authored Android inputs live under `Scripts/Build/Android`. The generated top-level `CMakeLists.txt` and included fragments live under `Build/Android`; Gradle packaging, `.cxx`, FSL, and staging intermediates live under `Intermediate/Android`; handoff APKs live at `Binaries/Android/arm64-v8a/Debug/JetEngineSandbox.apk` and `Binaries/Android/arm64-v8a/Release/JetEngineSandbox.apk`.

**Rationale**:

- These roots follow existing repository conventions and are already conceptually generated.
- A stable APK location makes quickstart, CI/local scripts, and user handoff deterministic.
- Separating authored and generated packaging enables safe regeneration and clean Git checks.

**Alternatives considered**:

- **Check generated CMake/Gradle projects into source**: rejected by the constitution and current repository pattern.
- **Leave the APK only in a deep Gradle output directory**: rejected because the location is tool-version-specific and difficult to consume reliably.

## Decision 15: Reject only known unsupported Vulkan capability before launch

**Decision**: Decode Android's packed `android.hardware.vulkan.version` feature when the package manager exposes a usable value. Reject a decoded known version below Vulkan 1.1. Treat an absent or undecodable value as `Unknown`, permit launch, and use named Vulkan renderer-initialization and first-presentation log records as the runtime authority.

**Rationale**:

- Package-manager feature reporting varies across devices and vendor builds; absence is not proof that a functioning Vulkan driver is unavailable.
- A known version below the requirement can be rejected early with a precise capability message.
- The production renderer path is the strongest evidence when static feature metadata is incomplete.
- Separating `Unknown` from `Unsupported` prevents false rejection while preserving safe failure before invalid rendering.

**Alternatives considered**:

- **Reject every device without a parseable feature value**: rejected because it can exclude valid Vulkan 1.1 hardware based on incomplete metadata.
- **Never inspect package-manager features**: rejected because known unsupported devices can be diagnosed before install/launch work.
- **Assume Vulkan support after API/ABI checks**: rejected because API level and ABI do not guarantee the required graphics capability.

## Source evidence from the pinned repository

The decisions above were derived from these repository sources:

- `Scripts/Build/Windows/JetEngineBuild.psd1`, `GenerateJetEngineSolution.ps1`, and `StageFoundationRuntime.ps1`: current generated-build ownership, module graph, path statement, shader staging, and pinned foundation revision.
- `Engine/Foundation/TheForge/Examples_3/Unit_Tests/Android_VS2019`: pinned target/source organization used as generator input evidence, not as the Android build system.
- `Engine/Foundation/TheForge/Examples_3/Build_Props/VS/Android.arm64.v8a.props`: native-app-glue, `ANativeActivity_onCreate`, Vulkan FSL, ARM64, definitions, link inputs, and packaging behavior translated into generated CMake/Gradle contracts.
- `Engine/Foundation/TheForge/Examples_3/Build_Props/VS/AGDEVersions.Android.props`: NDK revision baseline.
- `Engine/Foundation/TheForge/Common_3/OS/Android/Packaging`: `ForgeBaseActivity`, Gradle wrapper/plugin, manifest, and native/assets packaging layout.
- `Engine/Foundation/TheForge/Common_3/OS/Android/AndroidBase.cpp`: `android_main`, `AndroidMain`, and Android app-command lifecycle ordering.
- `Engine/Foundation/TheForge/Common_3/Application/Interfaces/IApp.h`: Android expansion of `DEFINE_APPLICATION_MAIN`.
- `Engine/Foundation/TheForge/Common_3/OS/Interfaces/IOperatingSystem.h`: Android `WindowHandle` representation.
- `Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp`: current application composition, window capture, reload mapping, and shutdown behavior.
- `Engine/Source/Runtime/ForgeBackend/Private/ForgeGraphicsDevice.cpp`: current Win32-only window conversion and renderer diagnostics.
- `Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp`: initialized/running/shutdown state transitions and session-preserving non-shutdown surface unload.
- `Docs/Architecture/Decisions/0004-use-foundation-application-host.md`: current Windows-scoped entry ownership decision and the need for a new Android ADR.
- [Android Studio: Link Gradle to your native library](https://developer.android.com/studio/projects/gradle-external-native-builds): one top-level CMake script, target/ABI selection, and Gradle packaging behavior.
- [Android NDK: Build systems](https://developer.android.com/ndk/guides/build): CMake as an official NDK build system.
- [Android NDK: CMake](https://developer.android.com/ndk/guides/cmake): SDK CMake/Ninja invocation and guidance to keep compiler/link settings in CMake.

## Research conclusion

The viable Android architecture is not a new example application and not a Java integration layer. It is the existing Sandbox and `JetEngineApp` connected to the pinned foundation's native Android host, plus two explicit native lifecycle adaptations: late-bound presentation-window ownership and a session-preserving surface-recreation reason. Gradle `externalNativeBuild` drives one generated CMake/NDK graph and packages its Debug or Release `ForgeGame` library, avoiding the blocked AGDE dependency while keeping every concrete Android project artifact generated. Configuration-specific source and linker selection keeps investigation tooling available in Debug and provably absent from Release.
