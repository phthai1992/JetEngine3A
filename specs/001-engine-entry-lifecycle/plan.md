# Implementation Plan: Engine Entry Lifecycle

**Branch**: `001-engine-entry-lifecycle` | **Date**: 2026-08-02 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification for one JetEngine-owned entry path, an engine lifecycle based on the selected foundation host, and a triangle proof.

## Summary

Create one Windows desktop executable whose private `JetEngineApp` uses the pinned foundation application's lifecycle to host a JetEngine runtime session. `JetEngineApp` is the only production class that inherits the foundation application type and it delegates `Init`, `Load`, `Update`, `Draw`, `Unload`, and `Exit` to `EngineRuntime`. `EngineRuntime` remains foundation-agnostic, owns subsystem/game ordering, and preserves the game-owned World across normal render-surface reloads. For every full unload, game/World shutdown precedes surface/graphics release; `Exit` finalizes durable services. A The Forge device reset then follows the upstream full reset/reinitialization lifecycle and creates a new session. The first integration slice launches Sandbox, clears a window, and renders a triangle through engine-owned RHI contracts.

## Technical Context

**Language/Version**: C++17, selected to match the existing Windows foundation projects and MSVC v142 baseline.

**Primary Dependencies**: Pinned The Forge (`7443530e`) for the private host, Direct3D 12 renderer, resource loader, and FSL shader build step; C++ standard library for JetEngine-owned contracts.

**Storage**: N/A for the first runtime slice; versioned Sandbox configuration and shader source are inputs, while binaries, compiled shaders, captures, and intermediate files are generated.

**Testing**: Native module/unit tests, lifecycle-observer integration tests, an `Automation|x64` finite-frame smoke executable, deterministic screenshot capture with a foreground-pixel assertion, and static forbidden-include validation.

**Target Platform**: Windows 10 22H2+ or Windows 11 x64, MSVC v142, at least four physical CPU cores, 16 GiB RAM, and a current-driver Direct3D 12 discrete GPU with at least 4 GiB dedicated VRAM; the Windows SDK must be compatible with the foundation's `PC_VS2019` build graph.

**Project Type**: Native desktop engine executable and static/runtime module graph.

**Performance Goals**: For each of three clean staged `Automation|x64` launches on the specified Windows D3D12 development profile, submit the first triangle frame for presentation within 5 seconds measured from static `JetEngineApp` construction to the existing host presentation call; the same run must pass the foreground-pixel capture assertion. Maintain a responsive render loop and resume after 20 resize/minimize-restore cycles.

**Constraints**: Exactly one production process entry; one private foundation-host translation unit; no foundation type in a JetEngine public header; single-threaded main loop; startup must unwind partial state because host failure paths do not invoke normal unload/exit callbacks; The Forge owns device-reset recovery and JetEngine must not add a competing recovery loop.

**Scale/Scope**: One Sandbox project, one window, one active game/runtime session, one render surface, an untextured triangle, and Debug/Release/Automation x64 configurations. `Automation|x64` is test-only and consistently defines `AUTOMATED_TESTING` for the Launcher and the The Forge App/OS/graphics/resource-loader units that condition fixed timestep or screenshot capture; it is not a shipping configuration. Multi-window, a JetEngine-owned device-recovery loop, dynamic project selection, physics, audio, and advanced rendering are excluded. The Forge's standard full device-reset/reinitialization sequence is in scope.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

| Principle | Plan assessment | Status |
|---|---|---|
| I. Dependencies Flow Toward the Engine | The program composes EngineRuntime, ForgeBackend, and the selected project; runtime modules do not depend on a project. Sandbox consumes only public contracts. | Pass |
| II. The Forge Is Contained by Approved Private Integration Boundaries | ADR-0004 and constitution v2.0.0 permit only private `Launcher/Private/FoundationHost` in addition to `ForgeBackend`. The host adapts IApp/application entry only; ForgeBackend remains the graphics translator and all public contracts remain Forge-free. | Pass |
| III. Core Remains Foundational | Core only supplies values, diagnostics, and job contracts. Lifecycle, window, graphics, and game policy stay outside Core. | Pass |
| IV. Cross-Module Architecture Requires an ADR | Accepted ADR-0004 records the private host, lifecycle ownership, device-reset semantics, verification, and removal strategy; ADR-0002 records its narrow partial supersession. | Pass |
| V. Public Contracts State Ownership and Lifetime | `EngineRuntime`, render-surface, game-client, frame, and shutdown ownership are specified in [data-model.md](data-model.md) and [contracts](contracts/). | Pass |
| VI. Implementation Includes Proportional Verification | The implementation will include lifecycle order, startup-failure, resize/minimize, screenshot, and forbidden-include checks. | Pass |
| VII. Generated Output Is Never Source | Build products, compiled shaders, captures, and foundation Art remain generated/staged data and are excluded from authored source. | Pass |

**Post-design re-check**: The selected design preserves every public backend boundary. ADR-0004, the constitution amendment, and architecture documentation are accepted. Source implementation remains gated on the remaining Phase 1 build-preflight and generated-output setup.

## Project Structure

### Documentation (this feature)

```text
specs/001-engine-entry-lifecycle/
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/
│   ├── engine-runtime-lifecycle.md
│   └── foundation-host-boundary.md
└── tasks.md                 # Created later by speckit-tasks
```

### Source Code (repository root)

```text
Engine/
├── Source/
│   ├── Programs/Launcher/
│   │   └── Private/FoundationHost/  # JetEngineApp : IApp; no public headers
│   └── Runtime/
│       ├── Application/Public/      # engine-facing lifecycle and input contracts
│       ├── EngineRuntime/{Public,Private}/
│       ├── GraphicsRHI/Public/      # handles, frame, surface, command contracts
│       ├── ForgeBackend/{Public,Private}/
│       ├── RenderCore/{Public,Private}/
│       └── Renderer/{Public,Private}/
├── Shaders/                         # future engine-owned renderer shaders only
└── Tests/                           # module and graphics integration tests

Framework/
â””â”€â”€ Source/GameFramework/{Public,Private}/  # minimal World identity/lifecycle

Projects/Sandbox/
├── Source/Sandbox/{Public,Private,Tests}/
├── Content/Shaders/Triangle/        # Sandbox-owned proof shaders and FSL list
└── Tests/

Scripts/
â””â”€â”€ Build/Windows/                    # authored build manifest and generators

Build/
â””â”€â”€ Windows/                          # generated solution, projects and staged output (ignored)

Tests/
└── Integration/                     # launch, lifecycle, screenshot and boundary tests
```

**Structure Decision**: Keep the foundation host as a private component of the Launcher executable because it is the composition root and must hold `EngineRuntime` and the selected game factory. Keep `ForgeBackend` focused on translating GraphicsRHI. The host is an explicitly documented private foundation integration exception; it does not create a public module contract.

## Complexity Tracking

| Violation | Why Needed | Simpler Alternative Rejected Because |
|---|---|---|
| The private Launcher host requires a narrow exception to the former ForgeBackend-only rule. | The foundation's application host owns the native entry, window, event pump, and exact reload lifecycle selected for v1. Its adapter must implement the foundation application interface. ADR-0004 and constitution v2.0.0 permit the host; ADR-0002 is partially superseded only for that path. | Putting the host in `ForgeBackend` makes a low-level RHI adapter own or depend on `EngineRuntime` and project composition; writing a separate native JetEngine loop discards the chosen foundation lifecycle. |
