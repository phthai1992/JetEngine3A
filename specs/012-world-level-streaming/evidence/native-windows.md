# Phase 8: Windows native/profile acceptance

- Date: 2026-11-05.
- Native status: **Passed — 18 selections, 12,090/12,090 case executions**.
- T108 complete: registered Windows fixtures also pass **15/15**.
- Authority: accepted ADR-0025, Constitution 4.0.0; existing dirty work preserved.

## Executed matrix

Every row below includes the full registered native inventory and public-header /
actual compiler include checks. Windows builds both production applications;
CombinedTests also calls both independent project factories/codecs. Counts are
executions, not unique tests or additional physical/GPU acceptance.

| Project | Profile | Debug | Release | Automation |
|---|---|---|---|---|
| Sandbox | Legacy | [679/679](../../../Saved/Validation/012p8-final2/WSN/Windows-Debug/report.json) | [657/657](../../../Saved/Validation/012p8-final2/WSN/Windows-Release/report.json) | [679/679](../../../Saved/Validation/012p8-final2/WSN/Windows-Automation/report.json) |
| ContentValidation | Legacy | [679/679](../../../Saved/Validation/012p8-final2/WCN/Windows-Debug/report.json) | [657/657](../../../Saved/Validation/012p8-final2/WCN/Windows-Release/report.json) | [679/679](../../../Saved/Validation/012p8-final2/WCN/Windows-Automation/report.json) |
| Sandbox | PlayObjects | [679/679](../../../Saved/Validation/012p8-final2/WSP/Windows-Debug/report.json) | [657/657](../../../Saved/Validation/012p8-final2/WSP/Windows-Release/report.json) | [679/679](../../../Saved/Validation/012p8-final2/WSP/Windows-Automation/report.json) |
| ContentValidation | PlayObjects | [679/679](../../../Saved/Validation/012p8-final2/WCP/Windows-Debug/report.json) | [657/657](../../../Saved/Validation/012p8-final2/WCP/Windows-Release/report.json) | [679/679](../../../Saved/Validation/012p8-final2/WCP/Windows-Automation/report.json) |
| Sandbox | LevelStreaming | [679/679](../../../Saved/Validation/012p8-final2/WSL/Windows-Debug/report.json) | [657/657](../../../Saved/Validation/012p8-final2/WSL/Windows-Release/report.json) | [679/679](../../../Saved/Validation/012p8-final2/WSL/Windows-Automation/report.json) |
| ContentValidation | LevelStreaming | [679/679](../../../Saved/Validation/012p8-final2/WCL/Windows-Debug/report.json) | [657/657](../../../Saved/Validation/012p8-final2/WCL/Windows-Release/report.json) | [679/679](../../../Saved/Validation/012p8-final2/WCL/Windows-Automation/report.json) |

The new prepared checkpoint test passes in RuntimeTests and CombinedTests: full
operation identity qualification, monotonic elapsed observations and unchanged
intent/state. Ordinary authoring compiles the streaming seats without native
Level/parser/private roots. New negative fixtures reject L3 Level handles,
ordinary-header native/parser exposure and public-to-Private includes.

[Windows fixtures](../../../Saved/Validation/012p8-final2/fixtures/Windows/Windows-Debug/report.json)
cover deterministic cooking/atomic closure, INI/startup/identity operations, evidence
negative controls, documentation/ownership, Foundation/math, generated-output
isolation and module/compiler boundary fixture controls. All 15 checks pass.

## Reproduction and identity

[Executed driver](../../../Saved/Validation/012p8-run-matrix.ps1), stage Windows,
runs the registered runner serially for all six project/profile selections with
Configuration=All. No SkipBuild or unregistered-suite substitution was used.

- Revision: `f8e196323703ada371b473534283df88d1199c0b`.
- BuildFingerprint: `E2614AC3DECEE231DEB26A5F61A975ABF2925DBC24FB7391F3B8BF0FCC54AA5B`.
- Catalog SHA-256: `C2F0A7733A3B23E23BA2DE47C66B65690E7ADD92EE9A3D6D0A4DA0B3083A2012`.
- Unchanged resource-profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
- [Source snapshot](../../../Saved/Validation/012p8-final2/Windows-source.json)
  and [dirty input hashes](../../../Saved/Validation/012p8-final2/source-inputs.json).
- [Artifact bindings](../../../Saved/Validation/012p8-final2/Windows-artifact-bindings.json):
  3,330 at-execution executable/package/fixture bindings to 312 content-addressed
  archived files. Historical reports are not rewritten when later builds share
  output paths. Authored prose may be reconciled after execution; native inputs
  remain bound by BuildFingerprint.

Initial boundary-development failures were corrected before this matrix: the
old checks accepted native Level leakage and own-module public-to-Private includes;
the new foundation fixture initially matched its enclosing Tests path instead of
the module-local Public/Private path. Neither attempt is counted as a pass.

The earlier 012p8-final matrix predates the production harness correction. Its
Windows process had completed native shutdown, but PowerShell lost ExitCode
without an early process-handle borrow. The helper now retains that handle;
zero/nonzero-exit self-tests pass. The full final2 matrix above was rebuilt and
executed after that test-script change; old observations are not relabelled.

This native matrix proves headless lifecycle/accounting/extraction and compilation,
not real fence completion, visible pixels, Android execution or OS window loss.
