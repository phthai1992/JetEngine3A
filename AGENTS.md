# JetEngine — Agent Instructions

Scope: repository engineering work (Constitution 5.0.0 active).

## Non-Negotiable Architecture Invariants

1. **Unreal is design reference only**: borrow layering and vocabulary, never UObject, reflection, codegen, or GC ([ADR-0008](Docs/Architecture/Decisions/0008-handle-based-entity-core.md)).
2. **Filament/Vulkan containment**: `<filament/*>`, `<backend/*>`, `<utils/*>`, `<math/*>`, and `<vulkan/*>` headers are allowed ONLY inside `Engine/Source/Runtime/FilamentBackend/Private/**` (zero leaks into any `Public/` header).
3. **Platform OS/NDK containment**: Win32 and Android NDK headers are allowed ONLY inside `Engine/Source/Runtime/Platform/Private/**` (and Platform tests / standalone host tools).
4. **Core purity & math convention**: `Core` (`Engine/Source/Runtime/Core/Public/Math.h`) is pure C++ STL-only (zero external dependencies). `JetEngine::Math` is Right-Handed, column-major, OpenGL NDC `z in [-1, 1]`.
5. **Strict module DAG**: compile edges flow `Project -> Framework -> Engine` (downward L7 -> L0) and MUST obey `Scripts/Build/JetEngineModules.psd1`. No module includes another module's `Private/` headers.
6. **Decision & design discipline**: cross-module boundary or invariant changes require an accepted 1-page ADR in `Docs/Architecture/Decisions/` before merge; normal features use a 1–2 page Design Note in `Docs/Designs/`.
7. **Output & evidence honesty**: generated directories (`Build/`, `Binaries/`, `Intermediate/`, `DerivedData/`, `Saved/`, `Captures/`) stay gitignored and disposable. Never fabricate or rewrite `Failed`, `Deferred`, or `Inconclusive` results.

## Design & Planning Priority (Strict Order)

When planning features, writing Design Notes, or refactoring, apply this priority order (higher wins on trade-offs) and consult [DESIGN-GUIDELINES.md](Docs/Architecture/DESIGN-GUIDELINES.md):

1. **Architecture Boundaries**: obey DAG `L7 -> L0`, `Public/` vs `Private/` containment, and pure STL `Core`.
2. **Memory Safety & Bounded Resources**: single clear owner, RAII, deterministic teardown, atomic failure rollback, worker/GPU fence-safe release, and explicit caps ([resource-budgets.md](Docs/Validation/resource-budgets.md)).
3. **Performance & Hot-Path Discipline**: zero per-frame heap churn, contiguous/compact data, avoid `virtual`/pointer-chasing in inner loops, no steady-state blocking or GPU `WaitIdle`.
4. **Selective C++ SOLID**: SRP, narrow ISP interfaces, DIP via `Public/` contracts, and OCP via registration/composition — never turn hot paths into virtual OOP graphs.
5. **Engine-Idiomatic Patterns Only**: Handle/Dense Pool, Fixed-Slot Typed Storage/Domain, Immutable Descriptor/Snapshot, Narrow Interface + Capability Query, Fixed-Capacity Registry + Composition Root, Private Adapter/Bridge — reject App/Enterprise GoF OOP (`AbstractFactory`, `Visitor`, deep inheritance, `shared_ptr` graphs).

## Horizontal Extensibility & Anti-Patchwork Rules (Mandatory)

1. **No bolting features onto coordinators**: NEVER add concrete leaf component branches/methods (`StaticMesh`, `Camera`, `Light`, `RigidBody`, `Audio`...), extra constructor dependencies, `friend` backdoors, or default-stub optional hooks onto `PlayWorldState`, `PlayComponentDispatcher`, `World`, `EngineRuntime`, `IGameInstance`, `GpuContentStore`, or `FilamentResourceManager`. Extend through the designated seams ([ADR-0035](Docs/Architecture/Decisions/0035-horizontal-component-domains-and-world-storages.md), [ADR-0036](Docs/Architecture/Decisions/0036-runtime-subsystem-registry-and-narrow-game-contracts.md), [ADR-0037](Docs/Architecture/Decisions/0037-open-asset-type-registration-and-typed-gpu-pools.md)).
2. **Blast-Radius Stop Rule**: Before implementing any new Component, Subsystem, or Asset kind, complete the **Extension Seam & Blast-Radius Audit** in the Design Note ([Designs/README.md](Docs/Designs/README.md)). If the plan mutates >2–3 existing core/framework files or adds concrete-type switching to a coordinator, STOP and propose/refactor the extension seam via ADR rather than recommending a patchwork edit.
3. **Inspect structural warnings**: When running `Tests/Architecture/verify-architecture.ps1`, review `verify-structural-health.ps1` warnings (coupling signals: concrete types in coordinators, `I* > 15` virtuals, `friend > 3`, `Public/*.h > 12` includes; advisory size signals: `.cpp > 1200`, `.h > 350`, function `> 180`). Do not introduce new coupling warnings.

## Mandatory Query-First Protocol (Token Discipline)

Do NOT read an entire source file over 150 lines upfront. Always narrow first:

1. **Locate domain/module**: `python Tools/Agent/je-query.py cap <topic>` or `map` / `module <Name>`.
2. **Locate exact line ranges**: `python Tools/Agent/je-query.py sym <name>` or `outline <file>` (or `refs <pattern> --scope <Module>`).
3. **Read targeted slice**: read only `StartLine..EndLine` (±10 lines context).
4. **Close the loop**: after implementing a feature, update `Docs/Architecture/CAPABILITY-MAP.md` (3–5 lines) and verify via `Scripts/Verify.ps1`:
   - Inner loop: `powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module <Name>`
   - Pre-commit / PR: `powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier PR`
   - Architecture gates only: `powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-architecture.ps1`

### Local AI Offload (`Tools/Agent/ask-bonsai.ps1`)

When local `llama-server` (`llamacpp/bonsai-2.5-27b` via `opencode` CLI) is running, offload heavy reading (>150 lines, multi-file tracing), noisy build/test log filtering, and light mechanical tasks to it, keeping cloud models for planning, architecture, and final surgical edits:

- **One-shot read/trace** (stateless default — best for independent lookups & log filtering):
  `powershell -NoProfile -ExecutionPolicy Bypass -File Tools/Agent/ask-bonsai.ps1 -Mode read -Prompt "<task>"`
- **Task-scoped multi-turn investigation** (reuses KV cache via `-Task <slug>`; reset with `-ResetTask` when switching tasks or after major edits):
  `powershell -NoProfile -ExecutionPolicy Bypass -File Tools/Agent/ask-bonsai.ps1 -Mode read -Task "<slug>" -Prompt "<follow-up>"`
- **Tool / build / test execution & light edits** (`--agent build`):
  `powershell -NoProfile -ExecutionPolicy Bypass -File Tools/Agent/ask-bonsai.ps1 -Mode exec -Prompt "<command + summary rules>"`
- **No subagents & single-task execution**: send **one standalone, cohesive task per call** sequentially (1 local GPU — do NOT wrap Bonsai in `invoke_subagent` or fan out parallel `ask-bonsai.ps1` calls). Bonsai may freely use its own tools (file read/search, shell/build/test), but **must never spawn subagents** (enforced by prompt and `opencode.json` `subagent: deny`).
- **Wait discipline (strict)**: always pass `NotificationTimeoutSeconds: 1800` (30 minutes) when invoking `ask-bonsai.ps1` and **wait for Bonsai to finish**. Do NOT duplicate its work (do NOT call `read_file`, grep, or run parallel checks on the same files while Bonsai is still running); only intervene if the command exits non-zero or is genuinely stuck after the timeout.
- **Cloud fallback offload (`Tools/Agent/ask-flash.ps1`)**: when local `llama-server` is offline, offload read/exec tasks via `powershell -NoProfile -ExecutionPolicy Bypass -File Tools/Agent/ask-flash.ps1 -Mode read|exec -Effort medium|high -Prompt "<task>"` (automatic daily quota cascade: `gemini-3.5-flash-lite` -> `gemini-3.1-flash-lite` -> `gemma-4-31b-it` -> `gemma-4-26b-a4b-it`; set `NotificationTimeoutSeconds: 600` and wait).
- If local server is offline (exit code `3`), fall back cleanly to `Tools/Agent/ask-flash.ps1`, `Tools/Agent/je-query.py`, and direct targeted reads.

## Topic Router

- **Layers, DAG & lifecycle**: [ARCHITECTURE.md](Docs/Architecture/ARCHITECTURE.md)
- **Domain index & extension points**: [CAPABILITY-MAP.md](Docs/Architecture/CAPABILITY-MAP.md)
- **Governance & Constitution 5.0.0 rules**: [RULES.md](Docs/Architecture/RULES.md)
- **Design & planning guidelines (memory, perf, SOLID, patterns)**: [DESIGN-GUIDELINES.md](Docs/Architecture/DESIGN-GUIDELINES.md)
- **User-facing gameplay API principles (Simplified Unreal)**: [USER-API-PRINCIPLES.md](Docs/Architecture/USER-API-PRINCIPLES.md)
- **Active subsystem contracts**: [Contracts](Docs/Architecture/Contracts/README.md) & [Resource budgets](Docs/Validation/resource-budgets.md)
- **Architecture decisions (active & proposed ADRs)**: [Decisions/README.md](Docs/Architecture/Decisions/README.md)
- **Build & verification commands**: [BUILD.md](Docs/Build/BUILD.md)
- **Content, component, mesh & model authoring**: [authoring.md](Docs/Guides/authoring.md)
- **Feature Design Note template**: [Designs/README.md](Docs/Designs/README.md)

Historical pre-streamline specs (`specs/001..015`), Spec Kit history, and superseded Forge ADRs (`0002`, `0004`, `0005`, `0006`, `0010`) are archived under git tag `archive/pre-streamline-filament-m6`.
