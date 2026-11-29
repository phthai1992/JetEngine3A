# Validation tooling

Scope: repository-owned runners and evidence helpers. Owner: validation maintainers. Reviewed: 2026-11-07.

[BUILD.md](../../Docs/Build/BUILD.md) and [resource-budgets.md](../../Docs/Validation/resource-budgets.md) define verification scope,
commands, and acceptance ceilings. The [inventory](JetEngineValidation.psd1)
is the authority for suite ownership, platform applicability and fixture checks.

| Tool | Responsibility |
| --- | --- |
| [run-validation.ps1](run-validation.ps1) | Full or focused selection, build receipts, command timings and native/fixture execution |
| [run-validation-matrix.ps1](run-validation-matrix.ps1) | Sequential project/profile/configuration matrix, immutable attempts, artifact archives and resume |
| [ValidationEvidence.ps1](ValidationEvidence.ps1) | Source/composition/build/milestone bindings and exact required-suite assessment |
| [ValidationReuse.ps1](ValidationReuse.ps1) | Private input keys, verified preparation/execution caches and report snapshots |
| [test-validation-reuse.ps1](test-validation-reuse.ps1) | Stale-input, changed-log, interrupted-cache, selection and archive/resume controls |

Generated projects, fixtures, receipts and archives stay in ignored output roots.
Runtime modules gain no dependency on these tools. Device execution requires an
explicitly selected authorized target. Full inventory and focused development
results remain distinct; only observed Passed evidence can satisfy a required gate.
