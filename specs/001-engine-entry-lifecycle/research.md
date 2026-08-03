# Research: Engine Entry Lifecycle

## Decision: Use a private `JetEngineApp` foundation adapter in Launcher

**Decision**: Compile `JetEngineApp` as a private source file under `Engine/Source/Programs/Launcher/Private/FoundationHost`. It inherits the foundation application interface and is the only production location that invokes the foundation application-main macro. It default-constructs the EngineRuntime session for the initial fixed Sandbox target.

**Rationale**: The foundation's Windows macro creates the actual `main`, supplies the D3D12 Agility exports, constructs a static application object, and calls its Windows host. The Windows host creates the window before `Init`, runs the operating-system event loop, and owns resize/minimize behavior. Keeping the adapter at the executable composition root lets it own `EngineRuntime` without reversing `ForgeBackend` dependencies.

**Alternatives considered**:

- A normal Launcher `main` with a custom window loop: rejected for v1 because it duplicates the selected foundation host lifecycle.
- A host inside `ForgeBackend`: rejected because the graphics translator would acquire engine-runtime and project-composition responsibilities.
- Let Sandbox inherit the foundation application interface: rejected because it leaks the foundation into a project and violates the existing project boundary.

**Architecture decision**: Accepted ADR-0004 partially supersedes ADR-0002 for the
narrow `FoundationHost` exception. Constitution v2.0.0 permits only this additional
private path; ADR-0002 records the partial supersession.

## Decision: Split durable runtime state from render-surface state

**Decision**: `JetEngineApp::Init` establishes durable runtime services and `EngineRuntime`; `Load` establishes resources that depend on the current render surface; `Unload` removes only surface-dependent state; `Exit` ends the game and durable runtime services.

**Rationale**: The foundation calls `Unload(RELOAD_TYPE_RESIZE)` followed by `Load(RELOAD_TYPE_RESIZE)` for resize. During this path it skips a render frame; the game world must survive. A The Forge device reset instead performs `Unload(RELOAD_TYPE_ALL)`, `Exit`, window recreation, `Init`, and `Load`. JetEngine follows that supported sequence: `Exit` ends the old session/world and the next `Init` creates a new session/world. No second JetEngine recovery loop is introduced.

**Alternatives considered**:

- Recreate EngineRuntime for every resize: rejected because it destroys game state and conflicts with the specification.
- Put all graphics resources in `Init`: rejected because swapchain and target resources must be recreated after reload.

## Decision: Split full shutdown around The Forge Unload and Exit callbacks

**Decision**: For a full unload, `JetEngineApp::Unload` calls
`EngineRuntime::BeginShutdown` before `UnloadRenderSurface(Shutdown)`.
`JetEngineApp::Exit` then calls `FinalizeShutdown`. Resize calls only
`UnloadRenderSurface(Resize)`.

**Rationale**: The Forge Windows host calls `Unload(RELOAD_TYPE_ALL)` before
`Exit`. Splitting shutdown ensures Game EndPlay and World destruction happen before
surface/graphics release, while durable services still release last.

**Alternatives considered**:

- Do all shutdown in `Exit`: rejected because The Forge has already called
  `Unload`, violating the required game-before-graphics release order.
- Run full shutdown for every resize: rejected because resize must preserve the
  active game session and World.

## Decision: Keep automation configuration private to Launcher

**Decision**: `AutomationOptions` is a private Launcher configuration value, parsed
from command line only for smoke/integration runs. It records whether automation is
enabled, the finite frame/script sequence, screenshot/report requests, and a test
fault-injection mode. A separate private `AutomationRunState`, owned by the
long-lived `JetEngineApp`, records one-shot action progress across a The Forge
`Exit -> Init` reset. Neither is a Framework, Project, or public Engine contract.

**Rationale**: Automation is host test control rather than runtime/game behavior.

Keeping it private avoids giving projects access to test-only lifecycle controls while
still making the production entry path testable.

**Alternatives considered**:

- Publish it under Application/Public: rejected because no Engine consumer outside
  the private Launcher needs to own or retain it.
- Rely only on external scripts: rejected because deterministic frame limits and
  fault injection must be controlled by the launched host.

## Decision: Use a dedicated Automation build profile for The Forge capture

**Decision**: Add a non-shipping `Automation|x64` configuration. Its authored
build manifest compiles the Launcher and every applicable The Forge App, OS,
graphics, and resource-loader unit with `AUTOMATED_TESTING`; the normal Debug and
Release configurations do not define it. Runtime `--automation` flags control a
finite test script only after that configuration has been selected.

**Rationale**: The Forge's fixed timestep and D3D12 present-time screenshot path
are compile-time gated by `AUTOMATED_TESTING`; a command-line flag alone cannot
enable them. The Forge's configured fixed delta is `0.0167f`, so automation runs
have a stable timestep without changing the production configurations.

**Alternatives considered**:

- Define `AUTOMATED_TESTING` only for JetEngine Launcher sources: rejected because
  the Foundation units that own timestep and screenshot capture would still omit
  their guarded code.
- Enable it in Debug and Release: rejected because test-only behavior would leak
  into developer and shipping-like builds.

## Decision: Make the five-second startup criterion reproducible

**Decision**: The `Automation|x64` harness records a monotonic start timestamp
when the foundation-generated `main` constructs its static `JetEngineApp`, and
records the existing host presentation call for the first triangle frame.
Every one of three clean launches must be at or below 5,000 ms and the same run
must pass the screenshot foreground-pixel assertion. The profile is Windows 10
22H2+ or Windows 11 x64, MSVC v142, at least four physical CPU cores, 16 GiB RAM,
and a current-driver D3D12 discrete GPU with at least 4 GiB VRAM. Runs use staged
precompiled shader/Art output, have no prior Sandbox process or debugger/profiler,
and do not require clearing the OS file cache.

**Rationale**: This measures the user-visible startup path from host creation
through first presentation while excluding build/shader-cook time. Requiring all
three independent process launches to pass catches intermittent stalls without
turning a startup guardrail into a frame-time or FPS target.

**Alternatives considered**:

- Measure from the first `Tick`: rejected because it hides process, window, and
  initialization regressions.
- Measure every rendered frame: rejected because frame throughput is a separate
  performance concern.
- Clear the OS file cache between trials: rejected because it is privileged,
  non-portable, and not representative of normal development launches.

## Decision: Make startup failure cleanup explicit

**Decision**: Each initialization phase returns a named result, records the last completed stage, and invokes reverse-order cleanup itself before returning failure to the foundation host.

**Rationale**: In the Windows foundation host, a failed `Init` or `Load` returns from the program without automatically invoking application `Exit` or `Unload`. Relying on normal shutdown would leak partial state and obscure the failure stage.

**Alternatives considered**:

- Assume host `Exit` always follows a failed callback: rejected; source inspection shows it does not.
- Use process termination as cleanup: rejected because resource ownership and diagnostics would be untestable.

## Decision: Preserve an engine-owned public lifecycle contract

**Decision**: `EngineRuntime` and project/game code use engine-owned lifecycle values (`RenderSurfaceDesc`, `ReloadReason`, `InputSnapshot`, `FrameContext`, and `RuntimeStage`) only. Foundation types are converted inside the private host and backend.

**Rationale**: The accepted backend-isolation decision requires public interfaces to use engine-owned handles and descriptors. It also permits the same game contract to outlive the initial host implementation.

**Alternatives considered**:

- Expose the foundation reload descriptor to EngineRuntime: rejected because it leaks backend ownership and lifetime policy.
- Let projects directly record native draw commands: rejected because projects must consume public engine contracts only.

## Decision: Generate the Windows foundation build graph from versioned scripts

**Decision**: Keep the authored build manifest, prerequisite validator, and solution
generator in `Scripts/Build/Windows`; generate the VS2019-style solution and projects
beneath ignored `Build/Windows`. Follow the existing
`Examples_3/Unit_Tests/PC_VS2019/01_Transformations.vcxproj` integration pattern:
MSVC v142, `Renderer.lib`, `OS.lib`, FSL targets, and staged runtime files. Keep this
feature to one Windows executable.

**Rationale**: The repository has no authored native build target yet, and its
generated-artifact policy plus `.gitignore` intentionally exclude `Build/`.
Versioned scripts make a clean checkout reproducibly generate IDE files without
committing generated solution/project output. The selected foundation provides a
known Windows project graph while its source currently has no CMake entry point.

**Alternatives considered**:

- Commit `JetEngine.sln` and `.vcxproj` files under `Build/Windows`: rejected
  because they are ignored generated output and conflict with repository policy.
- Introduce a cross-platform build system now: rejected as a separate
  architecture/build-system feature.
- Depend on prebuilt foundation libraries without staging assets or FSL output:
  rejected because the reference project requires generated shader and runtime files.

## Decision: Keep the first World observable but deliberately small

**Decision**: Add `GameFramework::World` with an immutable identity plus
`BeginPlay`, `EndPlay`, and a read-only playing-state query. Sandbox owns it;
`EngineRuntime` neither includes its header nor stores its pointer.

**Rationale**: It gives resize validation a concrete identity to preserve while
retaining the established Runtime-to-game callback boundary.

**Alternatives considered**:

- Introduce actors, scenes, ECS, transforms, or render-scene ownership: rejected
  because they exceed the entry vertical slice.

## Decision: Verify the lifecycle through deterministic smoke coverage

**Decision**: Provide a finite-frame automated mode, a lifecycle event recorder, failure injection at initialization and load boundaries, and a deterministic screenshot of the triangle proof. Automation creates a 1280x720 client surface and renders a documented saturated-red triangle over a dark clear color. The harness decodes RGBA8 and requires at least 1,024 red-predicate pixels (`R >= 180`, `G <= 130`, `B <= 130`) in the rectangle from 12.5% to 87.5% of both image dimensions.

**Rationale**: A non-empty capture can be only the clear color and therefore does not prove a triangle was rendered. The pixel predicate has no committed binary baseline, tolerates normal edge anti-aliasing, and still detects an absent triangle, wrong shader output, or presentation of only the clear frame.

**Alternatives considered**:

- Manual verification only: rejected because resize, startup-failure, and boundary regressions would be too easy to miss.
- Unit-test only EngineRuntime: rejected because it cannot prove host entry, presentation, or staged runtime files work together.

## Source Evidence

- `Common_3/Application/Interfaces/IApp.h`: defines the lifecycle and Windows `DEFINE_APPLICATION_MAIN` behavior.
- `Common_3/OS/Windows/WindowsBase.cpp`: opens the window before `Init`; calls `Init → Load → Update/Draw`; uses `Unload → Load` for reload; does not invoke normal cleanup after an `Init` or `Load` failure.
- `Common_3/OS/Windows/WindowsWindow.cpp`: resize requests `RELOAD_TYPE_RESIZE`.
- `Examples_3/Unit_Tests/src/01_Transformations/01_Transformations.cpp`: reference allocation, reload, command recording, submit, and presentation ownership.
- `Examples_3/Unit_Tests/PC_VS2019/01_Transformations.vcxproj`: Windows x64 build, FSL, library-link, and output-staging reference.
