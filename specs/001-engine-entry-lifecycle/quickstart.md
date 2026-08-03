# Quickstart: Validate the Engine Entry Lifecycle

## Prerequisites

1. Initialize the pinned foundation source:

   ```powershell
   git submodule update --init --recursive
   ```

2. Install the Visual Studio C++ toolset compatible with the foundation's Windows reference projects (`v142`) and a compatible Windows SDK.
3. Do not run The Forge `PRE_BUILD.bat`. JetEngine does not consume the upstream sample Art bundle; its build stages a JetEngine-owned runtime resource map and content directories.
4. Use an x64 Windows machine with a Direct3D 12-capable GPU.

## Build the First Windows Target

The implementation keeps its build manifest and generator under
`Scripts/Build/Windows`. Generate the ignored Visual Studio solution and projects
under `Build/Windows`, then build the Debug x64 `JetEngineSandbox` target:

```powershell
.\Scripts\Build\Windows\GenerateJetEngineSolution.ps1
msbuild .\Build\Windows\JetEngine.sln /t:JetEngineSandbox /p:Configuration=Debug;Platform=x64
```

Expected generated build products include the executable, staged foundation runtime
files, FSL shader output, and no authored changes below source-content directories.

## Build Profiles

| Profile | Optimization/symbols | Main-thread validation | Diagnostics | Automation/capture |
|---|---|---:|---:|---:|
| `Debug` | disabled / PDB | enabled | enabled | disabled |
| `Release` | `/O2`, linker folding / no PDB | disabled | compiled out | compiled out |
| `Automation` | `/O2` / PDB | enabled | enabled | enabled |

Release still performs required lifecycle state checks and returns named errors.
Only developer analysis work—thread-id validation, event vectors, JSON reports,
failure injection, finite scripted runs, and screenshot capture—is removed.

Runtime staging may also be invoked explicitly:

```powershell
.\Scripts\Build\Windows\StageFoundationRuntime.ps1 -Configuration Automation
```

The staging step creates `PathStatement.txt` for every configuration. Its resource
directories point only to JetEngine-owned runtime content, compiled shaders,
pipeline caches, and captures; no path refers to The Forge sample Art bundle.

## Manual Smoke Check

```powershell
.\Binaries\Win64\Debug\JetEngineSandbox.exe
```

Expected result:

1. One window opens and shows a cleared background plus a triangle.
2. Resizing the window preserves the running Sandbox session and resumes triangle rendering.
3. Minimizing skips presentation; restoring resumes it.
4. Closing the window exits cleanly; Debug also emits an ordered shutdown record.

## Automated Lifecycle Check

The implementation provides an `Automation|x64` mode that runs a deterministic finite number of frames, records lifecycle events, and captures a triangle screenshot. Build this test-only profile, which compiles the required The Forge units with `AUTOMATED_TESTING`:

```powershell
msbuild .\Build\Windows\JetEngine.sln /t:JetEngineSandbox /p:Configuration=Automation;Platform=x64
```

Then run the Automation executable:

```powershell
.\Binaries\Win64\Automation\JetEngineSandbox.exe --automation --capture-triangle
```

Or run the complete finite harness (including build, staging, lifecycle JSON,
RGBA8 decoding, visual predicate, and three clean timing trials):

```powershell
.\Tests\Integration\entry-lifecycle-smoke.ps1 -RunCount 3
```

Verify that the generated report records:

- one `Initialize`, one initial `LoadRenderSurface`, at least one `Tick` and `RenderFrame`, then one `BeginShutdown`, one `UnloadRenderSurface(Shutdown)`, and one `FinalizeShutdown` in that order;
- `UnloadRenderSurface(Resize)` followed by `LoadRenderSurface(Resize)` for each scripted resize;
- no render event while scripted minimized;
- a 1280x720 screenshot capture whose rectangle from 12.5% to 87.5% of both image
  dimensions contains at least 1,024
  saturated-red triangle pixels (`R >= 180`, `G <= 130`, `B <= 130`), rather than
  merely a non-empty clear-color image;
- three timing records, each at most 5,000 ms from static `JetEngineApp`
  construction to the existing host presentation call for the first triangle frame,
  with the visual predicate passing in the same trial.
- no foundation symbols in project/framework public-header validation.

Run this criterion only on the defined development profile: Windows 10 22H2+ or
Windows 11 x64; MSVC v142; at least four physical CPU cores, 16 GiB RAM, and a
current-driver D3D12 discrete GPU with at least 4 GiB VRAM. Test the staged build
with precompiled project shaders, no running Sandbox process, debugger, or profiler.
The OS file cache need not be cleared.

## Failure-path Checks

Run the two injected startup failures, then the separate The Forge reset scenario:

```powershell
.\Binaries\Win64\Automation\JetEngineSandbox.exe --automation --fail-stage=initialize
.\Binaries\Win64\Automation\JetEngineSandbox.exe --automation --fail-stage=load-surface
.\Binaries\Win64\Automation\JetEngineSandbox.exe --automation --inject-device-reset
```

Each startup-failure invocation must name the failed stage, avoid entering
update/render, perform reverse-order partial cleanup, and terminate without an
unhandled error.

The device-reset scenario must first reach a presentable frame, then record exactly
one The Forge full reset sequence: game/World shutdown before old surface release,
old-session Unload/Exit, host window/device recreation, new-session Init/Load, and
a new WorldId before triangle rendering resumes. Final capture/ordinary exit occurs
only after that post-reset frame; this full reset is not a normal resize.

The focused gates and complete matrix are:

```powershell
.\Tests\Integration\startup-failure-lifecycle.ps1
.\Tests\Integration\render-surface-reload.ps1 -Configuration Debug -CycleCount 20
.\Tests\Architecture\verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests
.\Tests\Integration\run-entry-lifecycle-validation.ps1
```
