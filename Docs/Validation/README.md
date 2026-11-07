# Validation and evidence

Scope: checks and result interpretation. Owner: validation maintainers. Reviewed: 2026-11-07.

The [validation inventory](../../Tests/Validation/JetEngineValidation.psd1) and
[module catalog](../../Scripts/Build/JetEngineModules.psd1) define selections. Use
Windows PowerShell 5.1 with process-local `-ExecutionPolicy Bypass`. Follow
[Windows](../Build/Windows.md) or [Android](../Build/Android.md) for build/run.

| Check | Entry point |
| --- | --- |
| Docs/links/history/protected records | `python Tests/Documentation/verify-documentation.py` |
| Spec Kit recovery fixtures | `Tests/Maintenance/test-speckit-update.ps1` |
| Constitution/approvals/frozen bodies | `Tests/Architecture/verify-forge-math-governance.ps1` |
| Native containment | `Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests` |
| Vocabulary | `Tests/Architecture/verify-world-vocabulary.ps1 -RunFixtureTests` |
| Dependencies | `Tests/Architecture/verify-module-dependencies.ps1 -Platform Windows -RunFixtureTests` |
| Module source/ADR links | `Tests/Validation/export-module-views.ps1 -Platform Windows -RunFixtureTests` |
| Evidence negative controls | `Tests/Validation/test-evidence.ps1`, `test-p2-live-evidence.ps1` |
| Profile/generation binding | `Tests/Validation/test-resource-profile.ps1` |
| Ignored outputs | `Tests/Architecture/verify-generated-output.ps1` |

Repeat dependency checks for Windows/Android, Sandbox/ContentValidation and
Legacy/PlayObjects/LevelStreaming. Module views cover both platforms. Full audits
use tracked/catalog inventories independently of `.rgignore`. Native Windows runs
suites; Android compilation/package inspection differs from selected-device execution.
Device use requires authorization for that exact target.

Receipts bind revision/build fingerprint, toolchain, profile/project, artifacts and
actual [resource-profile bytes](resource-budgets.md). Changed/missing profiles reject
stale binding. The maintained profile is an editorial reissue with unchanged limits;
old receipts retain their original hashes. Inspect status and exit code.

Deferred, Inconclusive, failed, unsupported and undeclared N/A never satisfy Passed.
Synthetic controls test assessment, not production acceptance. Diagnostic overflow
or export loss invalidates affected intervals; preserve failed/interrupted reports.

Historical Windows/selected MuMu acceptance does not establish physical ARM64,
OS-native TERM/INIT, thermal/battery, TSan/race-free or universal frame-time results.
Sampled/requested/category maxima are not total-process allocation peaks. The
[history register](../../specs/README.md) retains exact obligations. Maintenance
validation produces no new production milestone bundle.
