# Implementation Plan: Input Path

**Branch**: `009-input-path` | **Date**: 2026-08-22 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `/specs/009-input-path/spec.md`

## Summary

The engine already declares the whole input contract and already delivers it: the
snapshot type, the `Input` frame phase with its stated invariant, the game update
context that carries it, and a test proving a game observes what the host sends.
Nothing produces it. This feature adds the producer, the commitment point, and the
consumer, and changes no contract shape.

**Approach, in one paragraph.** The private foundation host polls the input system
the platform layer already initializes and updates for it, naming every device
input by **string** through the foundation's public binding interface, so no
non-`Interfaces` foundation header is included and no foundation enumerator ever
appears in JetEngine source. Polling yields a plain reading — floats and booleans,
no foundation types — which a **pure private assembler** turns into the snapshot:
it derives the press and release edges against its own previous mask, derives the
pointer delta from consecutive positions, and applies the interruption policy.
Being pure, that assembler is fully testable with no device and no window, which
is what puts stories 2, 3, and 4 inside the headless suite. The engine session
copies one snapshot per frame at the `Input` phase and hands readers the copy, so
the documented immutability becomes a property of the code. The sample game steers
its viewpoint from that snapshot, and writes the viewpoint transform only when the
accumulated input is non-zero, so a run with no input touches nothing and every
gate features 005 through 007 established keeps its meaning.

**The governance question the spec raised (FR-022) is resolved and the answer is
no ADR.** `Common_3/Application/Interfaces/IApp.h` — already included by
`JetEngineApp.cpp` — itself includes `Common_3/OS/Interfaces/IInput.h`, so the
input interface is already in scope in the one file that needs it; the same file
already includes `Common_3/OS/Interfaces/IOperatingSystem.h`, so an `OS/Interfaces`
header in the private host is established, scanned, and accepted practice. No
module is added, no dependency direction changes, no public lifecycle changes, and
no backend knowledge is exposed. See research [R1](research.md#r1) for the evidence
and the Constitution Check below for the principle-by-principle result.

## Technical Context

**Language/Version**: C++17, MSVC for Windows and NDK clang for Android — unchanged
from every prior feature.

**Primary Dependencies**: The pinned The Forge submodule, reached only through
`Common_3/Application/Interfaces/IApp.h` and `Common_3/OS/Interfaces/IInput.h`
inside `Launcher/Private/FoundationHost`. No new third-party dependency, no new
module, no new build target.

**Storage**: None. Input is per-frame value data that is never persisted.

**Testing**: The existing headless test targets. `FoundationHostTests` gains the
assembler suite, `JetEngineRuntimeTests` gains the commitment and immutability
suite, and the Sandbox test target gains the steering suite. Both device legs use
the existing Android integration scripts.

**Target Platform**: Windows x64 and Android arm64-v8a, both already supported.

**Project Type**: Native game engine — a program (`Launcher`) hosting runtime
static libraries, per `01-architecture-overview.md`.

**Performance Goals**: One device poll per frame, bounded by the number of declared
buttons; no allocation on the input path; no measurable change to frame time.

**Constraints**: Frame thread only. No foundation type in any public contract. The
public snapshot shape is fixed. With no input, behaviour must be identical to the
pre-feature build.

**Scale/Scope**: Fourteen digital buttons, one pointer, one scroll axis, one
sample per frame. Three modules touched — the private host, the engine session, and
the sample game — plus documentation and both authored build manifests.

## Constitution Check

*GATE: evaluated before Phase 0 research, re-evaluated after Phase 1 design.
Result both times: **pass, no violations, no ADR required**.*

| Principle | Result | Evidence |
|---|---|---|
| **I. Dependencies flow toward the engine** | Pass | The change is confined to a program (`Launcher`), one runtime module (`EngineRuntime`), and one project (`Sandbox`). The program depends on runtime modules, never the reverse. `Application` gains no dependency; its snapshot type is untouched. |
| **II. The Forge is contained** | Pass | Every foundation call lives in `Launcher/Private/FoundationHost`, the boundary the constitution names and `verify-foundation-boundary.ps1` allowlists. Only `OS/Interfaces/IInput.h` is used — the same class of header as the `OS/Interfaces/IOperatingSystem.h` that file already includes — and never `OS/Input/InputCommon.h`, which is not an interface header. Device inputs are named by string literal, so no foundation enumerator appears in JetEngine source and no foundation type crosses into a public contract. |
| **III. Core remains foundational** | Pass | `Core` is untouched. So is `Application`: the snapshot type is filled by a producer, not changed. |
| **IV. Cross-module architecture requires an ADR** | Pass — none required | No module, program, or project type is added or removed. No dependency is added, removed, or reversed. No public lifecycle changes: the `Input` phase and its invariant are already accepted and documented, and this implements them. No persistent format. No backend-specific knowledge is exposed. The only public additions are two additive read accessors on `EngineRuntime`, which principle IV does not list as a trigger. If implementation pressure ever forces a widened snapshot, spec FR-022 stops the work and this answer changes. |
| **V. Public contracts state ownership and lifetime** | Pass, with obligations | The committed snapshot is owned by the session, borrowed for the frame, valid for exactly that frame, and frame-thread only. Those terms are written into `InputSnapshot.h`, `IGameInstance.h`, the new accessors, and both lifecycle documents in the same change. Cross-layer data stays a value type — no pointer, no device handle. |
| **VI. Proportional verification** | Pass | The assembler's rules are pinned by a headless suite that needs no device; the commitment and immutability rules by the engine suite; the consumer by the project suite. The two device legs are recorded honestly per the 006/007 rule. Documentation changes in the same contribution. |
| **VII. Generated output is never source** | Pass | Only authored manifests are edited; the generated solution and the Android project are regenerated from them. |

Additional binding rules checked:

- **`verify-world-vocabulary.ps1`** scans `World`, `RenderCore`, `Renderer`, and
  `ObjectRuntime`. This feature touches none of them, and the viewpoint-steering
  rule lands at L7 where gameplay vocabulary belongs.
- **`09-runtime-layers.md` placement**: sampling a device is a host concern (the
  layer the foundation drives); committing a value for the frame decides *when*
  and is therefore L4; interpreting what an input means is a game rule and is
  therefore L7 until a gameplay framework exists. Rule 5's inversion is respected —
  the compile edge points down, only the call points up.
- **`07-implementation-sequencing.md`**: no generic system is added. There is no
  action layer, no binding abstraction, and no input subsystem — one producer, one
  commitment, one consumer.

## Project Structure

### Documentation (this feature)

```text
specs/009-input-path/
├── plan.md              # This file
├── research.md          # Phase 0 output — twelve decisions, each with evidence
├── data-model.md        # Phase 1 output — the values and their state rules
├── quickstart.md        # Phase 1 output — how to run and verify the feature
├── contracts/
│   └── input-contract.md   # Phase 1 output — the contract clauses C1..C12
├── checklists/
│   └── requirements.md     # Written by /speckit-specify, all items passing
└── tasks.md             # Phase 2 output — NOT created by /speckit-plan
```

### Source Code (repository root)

```text
Engine/Source/Programs/Launcher/
├── Private/FoundationHost/
│   ├── InputSampleAssembler.h      # NEW — pure, no foundation types: edge
│   │                               #   derivation, pointer delta, interruption
│   ├── ForgeInputSource.h          # NEW — the authored binding table and the
│   │                               #   poll that fills a plain device reading
│   └── JetEngineApp.cpp            # EDIT — register bindings once, poll each
│                                   #   Update, publish, reset on interruption
├── Tests/
│   ├── FoundationHostLifecyclePolicyTests.cpp   # unchanged
│   └── InputSampleAssemblerTests.cpp            # NEW — US2, US3, US4 headless
└── README.md                       # EDIT — the host's production role

Engine/Source/Runtime/Application/
├── Public/InputSnapshot.h          # EDIT — documentation only: production,
│                                   #   units, edges, interruption, affinity
└── README.md                       # EDIT — the same contract terms

Engine/Source/Runtime/EngineRuntime/
├── Public/
│   ├── EngineRuntime.h             # EDIT — CurrentInput() accessor
│   ├── IGameInstance.h             # EDIT — SessionInput() graphics-free seat
│   └── ../README.md                # EDIT — committed-sample ownership
├── Private/EngineRuntime.cpp       # EDIT — commit one copy at FramePhase::Input
└── Tests/
    ├── FramePhaseOrderTests.cpp    # EDIT — commitment happens before Tick
    └── InputCommitTests.cpp        # NEW — US3 immutability and identity

Projects/Sandbox/
├── Source/Sandbox/Public/SandboxGameInstance.h    # EDIT — steering state
├── Source/Sandbox/Private/SandboxGameInstance.cpp # EDIT — steer on input; write
│                                   #   nothing when accumulated input is zero
├── Source/Sandbox/Tests/SandboxInputSteeringTests.cpp # NEW — US1 and US6
└── Tests/SandboxPublicContractCompile.cpp # EDIT — snapshot shape guard (FR-021)

Scripts/Build/Windows/JetEngineBuild.psd1          # EDIT — three new test sources
Scripts/Build/Android/JetEngineAndroidBuild.psd1   # EDIT — the same three

Docs/Architecture/04-runtime-lifecycle.md   # EDIT — the Input phase row
Docs/Architecture/08-core-lifecycle-design.md # EDIT — the same row and the
                                              #   host-to-engine sequence
```

**Structure Decision**: No new module and no new build target. The producer belongs
in the private foundation host because that is where the accepted decisions seat
device translation; the commitment belongs in `EngineRuntime` because deciding
*when* is what L4 owns; the interpretation belongs in `Sandbox` because what an
input means is a game rule. Two new private headers exist for one reason: to make
the rules pure functions that a test can drive with no device, following the
`ForgeSurfaceBindingState.h` and `ForgeDepthConvention.h` precedent that feature
007 set for exactly this purpose.

## Implementation Sequence

Each step leaves Windows buildable, per `07-implementation-sequencing.md`. The
steps map one-to-one onto the phases of [tasks.md](tasks.md); where the two ever
disagree, tasks.md is the executable authority and this section is the summary.

1. **The three test files enter the build graph, empty.** Manifests and the
   generated solution change once, before any behaviour exists, so every later
   step edits a file that already compiles and runs. (tasks Phase 1)
2. **The reading value and the assembler's retained state.** Pure, no foundation
   call, tested headless. This is deliberately ahead of the plumbing: it is what
   puts the rules stories 2, 3, and 4 are judged on inside a suite that needs no
   device. (tasks Phase 2)
3. **US1, the MVP: the path becomes real end to end.** Pointer delta and scroll
   complete the assembler's per-field production; the device source and the host
   wiring make a real sample; the sample game steers its viewpoint from it,
   writing the transform only when the accumulated input is non-zero. This needs
   **no engine change at all** — the game update context already carries the
   snapshot — which is what makes it a genuine standalone increment. (tasks
   Phase 3)
4. **US2: edges.** A press fires once. Same header as step 2, so it follows it
   rather than running beside it. (tasks Phase 4)
5. **US3: commitment.** One copy per frame at `FramePhase::Input`, readers get
   the copy, the two accessors land. (tasks Phase 5)
6. **US4: interruption and resume.** Defined in terms of step 4's edges, so it
   follows them. (tasks Phase 6)
7. **US5: the phone leg** — cross-compilation always, the two device legs when
   ARM64 hardware exists and recorded as deferred when it does not. (tasks
   Phase 7)
8. **US6 and documentation**: every pre-existing suite, both architecture scans,
   the integration gates, then the lifecycle documents and module contracts in
   the same contribution. (tasks Phases 8 and 9)

Steps 1 and 2 are the only ones that can overlap. Steps 5 and 6 can run in
parallel with each other once step 4 is done — they share no file. Everything
else is sequential, because each step depends on the previous one being
observable.

## Risks

| Risk | Why it matters | Mitigation |
|---|---|---|
| **Registering the binding table twice doubles every value.** The foundation's binding registration is additive — a second registration of the same name appends elements and the poll sums them, so a held button reads 2.0. The host deliberately survives a device-reset `Exit`→`Init` cycle, which is exactly where a second registration would happen. | A silent, platform-specific wrong value that only appears after a device reset — a path this repository already tests, so it would be caught, but late. | Register exactly once per process behind long-lived host state, and treat any non-zero value as held rather than comparing against 1.0. Both, not either. Pinned by a test that registers twice and asserts the reading is unchanged. See [R6](research.md#r6). |
| **A misspelled device name in the binding table resolves to nothing.** The foundation asserts on an unresolvable name in a debug build and is quiet otherwise. | A button that silently never fires on one platform. | Verify every declared name against the foundation's own name table as a task, and record the resolved binding count as a host diagnostic so a zero is visible in the lifecycle report rather than only in a debugger. See [R7](research.md#r7). |
| **Pointer delta is not available on the phone.** The foundation's raw pointer delta is populated on the desktop and is always zero on Android. | Taking the platform-supplied delta would give a phone that cannot look around, discovered only on hardware. | Derive the delta from consecutive positions on both platforms, which is also the only form that is expressed in the surface pixels FR-018 requires. See [R4](research.md#r4). |
| **A stray device event during an automation capture changes the image.** The visual reference gate compares a captured frame. | An intermittent, unreproducible gate failure with no bad code behind it. | Suppress device sampling while the automation capture option is enabled, and still advance the sequence so the path stays exercised. See [R10](research.md#r10). |
| **The sample scene stops being byte-identical with no input.** Four features' gates rest on it. | The feature would buy interactivity with a regression, which US6 exists to prevent. | The game writes the viewpoint transform only when the accumulated input is non-zero, so the zero-input path performs no write at all — not a write that happens to be identity. Pinned by a test and by the existing gates. See [R11](research.md#r11). |
| **Both device legs need ARM64 hardware that has been unavailable for three features.** | US5 cannot be closed without it. | Follow the established rule: cross-compile is required for completion, the device legs are recorded as deferred rather than passed, and the closure names exactly what remains. |

## Complexity Tracking

No Constitution Check violations, so this section is empty by design. Two new
private headers are added rather than putting the logic inline; that is not a
complexity exception but the repository's established testability pattern, and it
is justified in the Structure Decision above.
