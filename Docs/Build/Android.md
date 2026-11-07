# Android build and execution

Scope: ARM64 generation and selected-target execution. Owner: Android build maintainers.
Reviewed: 2026-11-07.

Use the pinned foundation Android dependencies and JDK/SDK/NDK/CMake/Gradle selected
by the [prerequisite checker](../../Scripts/Build/Android/VerifyAndroidPrerequisites.ps1).
Machine-local paths stay in local configuration/environment, never content.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1 -Project Sandbox -CompositionProfile LevelStreaming
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Project Sandbox -CompositionProfile LevelStreaming -Configuration Debug
```

ContentValidation is the independent alternative. Legacy/PlayObjects and Debug/Release
are separate selections with isolated packages/receipts. Generated CMake/Gradle,
cooked/shader data and APKs stay under ignored output roots. Native JetEngineApp
uses the pinned upstream Activity; no project Java/Kotlin gameplay owner is added.

Package inspection/native compilation need no device. Device execution requires
an explicitly authorized serial and ADB server. The validation runner accepts
`-Scope Device -Platform Android`, project/profile, `-DeviceSerial`, `-AdbServerPort`
and `-DeviceKind NativeArm64|MuMu`. Never select the first connected device implicitly.
MuMu/native-bridge execution is distinct from native physical silicon.

The focused [math runner](../../Tests/Integration/android-core-math.ps1) accepts a
selected serial/configuration, stages its stable binary, checks named cases/exit
status and cleans temporary device files. Package-only success is not execution.
Conventions cover radians, column vectors, TRS/parent composition and epsilon.

[Surface resume](../../Tests/Integration/android-surface-resume.ps1) requires the
exact upstream TERM_WINDOW marker, correlated PID/session/World, a later surface
generation and requested visual restoration. Missing observations stay Inconclusive;
a diagnostic host reload does not establish OS-native TERM/INIT.

The previous guide's historical verification remains retrievable byte-for-byte:

```powershell
git show 7b10b0142907d74e0bc260d3bbf93aa697a19f46:Docs/Build/Android.md
```

See [validation](../Validation/README.md), [history](../../specs/README.md) and
[authoring](../Guides/level-authoring-and-migration.md). Physical, thermal/battery
and OS-window-loss obligations remain separate from package/compiler success.
