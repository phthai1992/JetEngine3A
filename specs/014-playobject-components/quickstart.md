# Component Feature Validation Quickstart

This is the run guide for the implementation produced by [tasks](tasks.md).
T093–T096 provide the production runners and synthetic assessor controls; their
[tooling evidence](evidence/production-tooling.md) is separate from T097–T098's
required platform/production observations.

## 1. Prerequisites and authority

- ADR-0027 accepted and synchronized; existing repository toolchain prerequisites.
- Matching same-source build/cooked content for both native graphs; explicit
  project/profile/configuration on commands.
- Active feature selection remains specs/014-playobject-components independently
  of the actual Git branch.
- Use a fresh ignored output directory per execution; preserve failed attempts.
  Device execution requires explicit authorization/serial/kind, never discovery.

## 2. Focused native behavior

After implementation/catalog registration, from the repository root:

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -Module GameFramework

powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds WorldTests

powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-object-access-contracts.ps1 -Platform Windows -GameplayOnly -OutputDirectory Saved/Validation/014/contracts-windows
~~~

Expected: custom type reuse, multiple keys, Pending/Ready/Ending/Expired, no
callbacks inside Add, no owner restart, 100 mutation cycles, issuer invalidation,
startup Ready exception, root admission rollback and every failure/cleanup case.
World cases include apply-time KeepWorld, conditioning/shear rejection,
reflection/zero scale and unchanged legacy SetParent.

These are focused receipts, not the complete platform/profile acceptance matrix.
Exact methods/settings are in [API](contracts/component-api.md) and
[lifecycle](contracts/lifecycle-access.md); no full class bodies are duplicated here.

## 3. Authoring and pure checking

Run the cataloged component-cooker fixture:

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/component-cooker.ps1 -Platform Windows -OutputDirectory Saved/Validation/014/cooker-windows
~~~

Expected: create isolated v3 source with real project codecs; cook twice and
compare content keys; validate malformed graphs/data before gameplay construction;
preload Loaded has zero constructed owners/components; activate retained config.
Old v1/v2 vectors/default starter behavior still pass.

Explicit --schema 3 authoring and migrate-level dry-run/receipt/apply/resume/
rollback are tested in isolated copies. Do not run source migration on original
project content as part of this quickstart.

Project checker binaries accept the cooked directory argument:

~~~powershell
$componentCooker = 'Saved/Validation/014/cooker-windows'
./Binaries/Win64/LevelStreaming/Debug/SandboxLevelStreamingContentCheck.exe (Join-Path $componentCooker 'Sandbox-cooked')
./Binaries/Win64/LevelStreaming/Debug/ContentValidationLevelStreamingContentCheck.exe (Join-Path $componentCooker 'ContentValidation-cooked')
~~~

Use each project's freshly generated cooked directory from the preceding
component-cooker command. Expect real-codec validation and gameplayConstructors=0, not just generic
envelope acceptance.

## 4. Production scenarios

The Windows runner defaults to Debug and both projects. Select one explicitly
with `-Project Sandbox` or `-Project ContentValidation` when needed:

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/component-production-windows.ps1 -Configuration Debug -OutputDirectory Saved/Validation/014/production-windows
~~~

Expected for both independent projects: custom component reused on two owner
classes; 100 add/remove cycles; four mesh parts/camera; explicit view changes;
removing selected camera never reuses stale view; surface recreation preserves
component IDs and hook counts; unload expires only the target population.
Bind real render/resource observations and final census to build/profile/source.

Run `-RunSelfTests` separately for positive/negative assessor, package, binding
and restoration controls. Those results do not replace real production/GPU
observations. Do not repurpose old 011–013 logs. Every run requires a fresh output
directory, including after a failed/inconclusive attempt. Release disables native
probe selection and is reported Inconclusive by these production runners;
Release native/fixture matrices remain required separately.

The assessor requires actual submitted four-part and empty-camera-view records.
The existing observer samples Render.Content every 30 frames; an unobserved brief
empty view remains Inconclusive even if the component scenario reaches done.

## 5. Android build and explicit execution

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming
~~~

This builds/packages; it does not prove execution. For an authorized target:

~~~powershell
$componentDevice = 'AUTHORIZED_DEVICE_SERIAL'
$componentDeviceKind = 'MuMu' # choose MuMu or NativeArm64 for the actual target
$componentAdbPort = 5037     # replace with the actual explicit server port (e.g. 5061)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Android -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -DeviceSerial $componentDevice -DeviceKind $componentDeviceKind -AdbServerPort $componentAdbPort
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/component-production-android.ps1 -Configuration Debug -DeviceSerial $componentDevice -DeviceKind $componentDeviceKind -AdbServerPort $componentAdbPort -OutputDirectory Saved/Validation/014/production-android
~~~

Fill placeholders from the authorized target; no serial is preselected by this
guide. Repeat ContentValidation/Release as required by the declared inventory.
Physical ARM64 evidence is not inferred from emulation/native bridging.

## 6. Full delivery and documentation

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation-matrix.ps1 -Platform Windows -Scope Native -OutputDirectory Saved/Validation/014/windows-matrix
python Tests/Documentation/verify-documentation.py
~~~

Use the corresponding Android matrix only with explicit target parameters.
Run applicable fixture inventories and ordinary-header controls for both graphs;
do not substitute focused receipts for full selected coverage.

Verify recorded layout/RequestedBytes/capture/plan/asset/GPU bounds on each graph,
including 8192/64 admission ceilings and low-limit rejection cases. Check every
FR/SC/scenario against actual test/evidence paths and compare final live census
after certified drain. Capture failures and diagnostic loss honestly.

No frame-time, thermal, total-process peak or race-free claim follows from these
validation commands.
