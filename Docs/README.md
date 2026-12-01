# JetEngine Documentation

Living documentation for JetEngine under Constitution 5.0.0 (Google Filament Vulkan backend, L1 native `Platform`, pure C++ STL-only `Core` math).

| Topic | Document |
| --- | --- |
| Agent rules & query workflow | [AGENTS.md](../AGENTS.md) |
| Layers (L0–L7), module DAG & runtime lifecycle | [ARCHITECTURE.md](Architecture/ARCHITECTURE.md) |
| Domain status, entry headers & extension points | [CAPABILITY-MAP.md](Architecture/CAPABILITY-MAP.md) |
| Active engineering & governance rules (Constitution 5.0.0) | [RULES.md](Architecture/RULES.md) |
| Design & planning guidelines (memory, perf, SOLID, patterns) | [DESIGN-GUIDELINES.md](Architecture/DESIGN-GUIDELINES.md) |
| Subsystem contracts (10 active contracts) | [Contracts/README.md](Architecture/Contracts/README.md) |
| Architecture Decision Records (27 active ADRs) | [Decisions/README.md](Architecture/Decisions/README.md) |
| Memory, GPU & runtime resource ceilings | [resource-budgets.md](Validation/resource-budgets.md) |
| Windows & Android build and verification | [BUILD.md](Build/BUILD.md) |
| Component, Level, sectioned mesh & model authoring | [authoring.md](Guides/authoring.md) |
| Feature execution workflow, size-tier prompts & editable templates | [feature-workflow.md](Guides/feature-workflow.md) |
| Milestone execution workflow & prompt templates | [milestone-workflow.md](Guides/milestone-workflow.md) |
| Feature Design Notes (1–2 page template) | [Designs/README.md](Designs/README.md) |
| Active milestone roadmap (M7–M12, living/temporary) | [ROADMAP.md](ROADMAP.md) |

## Authority Order

Conflicts resolve in order: [RULES.md](Architecture/RULES.md) -> accepted [ADRs](Architecture/Decisions/README.md) -> [ARCHITECTURE.md](Architecture/ARCHITECTURE.md) & [Contracts](Architecture/Contracts/README.md) -> owning module `README.md`.

Historical pre-streamline specs (`specs/001..015`), Spec Kit history, closed plans, and 5 superseded Forge-era ADRs (`0002`, `0004`, `0005`, `0006`, `0010`) are archived under git tag `archive/pre-streamline-filament-m6` (`git show archive/pre-streamline-filament-m6:<path>`).
