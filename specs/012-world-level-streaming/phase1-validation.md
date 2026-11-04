# Feature012 Phase 1 validation

Completed 2026-11-04 (Asia/Bangkok). Scope: T001–T006 setup only. ADR-0025 was explicitly accepted for every affected owner on 2026-11-03; the decision/index preserve the actual approval text.

- Source revision: `29b373bd8dff6feb1b5175763a37b2692ab2c5fb`.
- Final native build-input fingerprint: `40A37AAB6B3B212DA50E3EDEFB8C22B2B4693470B25EBBE9694912291FE24EB7`.
- Unchanged resource profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
- Native libraries, existing source/include/reference/define settings and Legacy/PlayObjects output isolation are preserved; new code belongs to separate host/native verification targets.

| Check | Result | Evidence |
|---|---|---|
| Pre-source Legacy/PlayObjects, both projects | 12 Windows native/header selections Passed; 8 Android build/header selections Passed, device execution Open | [Baseline](baseline.md) |
| Windows Debug Legacy | 563/563 cases Passed; headers and actual include extraction Passed | [Report](../../Saved/Validation/012-phase1-validation/54dab56c53d545c39cfda77615fd80cd/native-final/Windows-Legacy/Windows-Debug/report.json) |
| Windows Debug PlayObjects | 563/563 cases Passed; headers and actual include extraction Passed | [Report](../../Saved/Validation/012-phase1-validation/54dab56c53d545c39cfda77615fd80cd/native-final/Windows-PlayObjects/Windows-Debug/report.json) |
| Android arm64 Debug | Build, 16 native executables, public headers and includes Passed; device execution Open | [Report](../../Saved/Validation/012-phase1-validation/54dab56c53d545c39cfda77615fd80cd/native-final/Android-Legacy/Android-Debug/report.json) |
| Windows architecture/validation fixtures | 11/11 checks Passed | [Report](../../Saved/Validation/012-phase1-validation/54dab56c53d545c39cfda77615fd80cd/fixtures-final/Windows-Debug/report.json) |
| Android architecture/validation fixtures | 14/14 checks Passed | [Report](../../Saved/Validation/012-phase1-validation/54dab56c53d545c39cfda77615fd80cd/fixtures-final/Android-Debug/report.json) |
| Host parser capability | 14 positive/negative controls Passed | [Controls](../../Saved/Validation/012-phase1-validation/54dab56c53d545c39cfda77615fd80cd/host-toml-final.log) |
| Existing graph compatibility | 8/8 platform/profile/project selections preserve existing target settings | [Graph comparison](../../Saved/Validation/012-phase1-validation/54dab56c53d545c39cfda77615fd80cd/graph-compatibility.json) |
| Actual compiler parser isolation | 67/67 observations: parser only in two Windows host targets per profile, absent from Android | [Compiler traces](../../Saved/Validation/012-phase1-validation/54dab56c53d545c39cfda77615fd80cd/parser-compiler-dependencies.json) |

## Delivered setup

- T002: exact all-owner approval/date recorded in ADR-0025 and its index, including narrow predecessor lineage.
- T003: accepted ownership, safe points, deferred readiness and content/provider edges synchronized in the six named architecture/module documents; runtime target remains distinguished from implemented eager profiles.
- T004: immutable same-source baseline receipts and current production/device availability captured before native/build/vendor changes; [baseline](baseline.md) records all hashes and selections.
- T005: unchanged upstream toml++ v3.4.0 single-header distribution and MIT license pinned by commit/hash; exact-byte Git attributes, host-only target grant, TOML 1.0/result-based configuration and ownership rejection fixtures. Byte checks are lazy on active host claims so native-only Android graphs need no parser files.
- T006: separate project-owned host and existing-game native harnesses registered in shared/Android/validation catalogs. Each host runs six syntax checks; each native smoke calls its real existing public project factory, checks the independent population (Sandbox 195; ContentValidation 133), advances frames with stable World identity and performs checked shutdown. Neither harness is a shipping dependency.

These setup smokes do not implement saved populations or additive native groups. T007/T008 must still provide actual independent saved-population/load-unload behavior and T009 must prove the shared need before generic SceneFramework/WorldLevelTool extraction. No LevelStreaming selector, new runtime lifecycle seat or new public gameplay API is claimed.

## Failure and external-evidence disposition

An initial Android prerequisite fixture reached a parser-file error before its intended negative control because unused host pins were checked eagerly. The resolver now checks bytes only on an active host grant, with a new unused-pin regression control; all final prerequisite/architecture fixtures pass.

One initial existing Windows NativeInputAdapter event-count assertion failed (62/63 FoundationHost cases). Production input code was unchanged. The isolated rerun passed 63/63 and both final full native selections passed 563/563. The cause of the single unreproduced event-count failure is not established. Initial logs remain available: [initial native input result](../../Saved/Validation/012-phase1-validation/54dab56c53d545c39cfda77615fd80cd/Windows-Legacy/Windows-Debug/FoundationHostTests.log) and [isolated retry](../../Saved/Validation/012-phase1-validation/54dab56c53d545c39cfda77615fd80cd/foundation-host-isolated-retry.log).

No Android device was selected/connected. Raw Android Native runner reports remain Failed at the explicit serial gate, after successful build/header checks. Native execution, physical-device, graphical production, actual shared GPU-fence and surface observations remain Open. They do not block this code-only setup task, and are not promoted to Passed or borrowed from historical evidence.

## Reproduction and receipts

Use the existing `Tests/Validation/run-validation.ps1` Native entry with Debug, Sandbox and each Legacy/PlayObjects profile on Windows; it builds/runs both project-owned harnesses through the same inventory. Use Android Debug to build both native harnesses; actual execution additionally needs a selected device. Fixtures use `-Platform All -Configuration Debug -Scope Fixtures`. Native platform/profile runs are serialized.

- [Serialized native driver](../../Saved/Validation/012-phase1-validation/54dab56c53d545c39cfda77615fd80cd/run-native.ps1).
- [Summary with report hashes](../../Saved/Validation/012-phase1-validation/54dab56c53d545c39cfda77615fd80cd/phase1-summary.json).
- [Final source identity](../../Saved/Validation/012-phase1-validation/54dab56c53d545c39cfda77615fd80cd/source-final.json).

Generated builds, logs, cooked fixtures and receipts remain ignored under Saved/Intermediate/DerivedData/Binaries. Documentation links and the read-only 16/16 checklist are checked separately. No pre/post implementation hooks are registered.
