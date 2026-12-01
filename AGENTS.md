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
4. **Selective C++ SOLID**: SRP, narrow ISP interfaces, DIP via `Public/` contracts, composition over inheritance.
5. **Engine-Idiomatic Patterns Only**: Handle/Pool, Immutable Descriptor/Snapshot, Narrow Interface + Facade, Private Adapter/Bridge, Boundary Factory, Composition Root — prefer plain structs/free functions over speculative GoF OOP.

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
- **Wait discipline (strict)**: always pass `NotificationTimeoutSeconds: 1200` (20 minutes) when invoking `ask-bonsai.ps1` and **wait for Bonsai to finish**. Do NOT duplicate its work (do NOT call `read_file`, grep, or run parallel checks on the same files while Bonsai is still running); only intervene if the command exits non-zero or is genuinely stuck after the timeout.
- If local server is offline (exit code `3`), fall back cleanly to `Tools/Agent/je-query.py` and direct targeted reads.

## Topic Router

- **Layers, DAG & lifecycle**: [ARCHITECTURE.md](Docs/Architecture/ARCHITECTURE.md)
- **Domain index & extension points**: [CAPABILITY-MAP.md](Docs/Architecture/CAPABILITY-MAP.md)
- **Governance & Constitution 5.0.0 rules**: [RULES.md](Docs/Architecture/RULES.md)
- **Design & planning guidelines (memory, perf, SOLID, patterns)**: [DESIGN-GUIDELINES.md](Docs/Architecture/DESIGN-GUIDELINES.md)
- **Active subsystem contracts**: [Contracts](Docs/Architecture/Contracts/README.md) & [Resource budgets](Docs/Validation/resource-budgets.md)
- **Architecture decisions (27 active ADRs)**: [Decisions/README.md](Docs/Architecture/Decisions/README.md)
- **Build & verification commands**: [BUILD.md](Docs/Build/BUILD.md)
- **Content, component, mesh & model authoring**: [authoring.md](Docs/Guides/authoring.md)
- **Feature Design Note template**: [Designs/README.md](Docs/Designs/README.md)

Historical pre-streamline specs (`specs/001..015`), Spec Kit history, and superseded Forge ADRs (`0002`, `0004`, `0005`, `0006`, `0010`) are archived under git tag `archive/pre-streamline-filament-m6`.
