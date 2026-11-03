# Executed evidence map

Updated 2026-11-03. This maps actual implemented oracles, separate from the planned task coverage. Source/profile/artifact reports remain the authority for execution status.

The final native matrices passed all14 platform/profile/configuration selections: Windows Debug549, Release527 and Automation549 cases per profile; Android522 cases per configuration, profile and project selection. Each includes82 Framework cases. Windows profile fixtures passed11 checks each; Android14 each. Paths are indexed in `Saved/Validation/011-final-windows-current.txt` and `011-final-android-current.txt`.

Current implementation and native coverage span all36 FRs,9 SCs and55 scenarios.
Final live runs and12 representative capture reviews are complete after the
selected MuMu was restarted. Debug qualified20-cycle, input/drop, native fence,
replacement/reset evidence remains distinct from Release's launch/OS-action/
capture scope and unavailable debug counters. See [closure](closure.md) and
[validation contract](contracts/validation-contract.md).

| Scenario | Implemented oracle |
|---|---|
| US1.1 | [US1 automatic hooks see native identity configured placement and one independent lifetime](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US1.2 | [US1 hidden objects with default disabled updates still prepare start stop and release](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US1.3 | [US1 zero and paused time suppress updates while scaled positive time reaches float callback](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US1.4 | [US1 hidden objects with default disabled updates still prepare start stop and release](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US1.5 | [US1 admission ordered updates share committed input without cross instance state](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US1.6 | [US1 typed and named admissions reuse exactly one native identity with constructor only configuration](../../Framework/Source/GameFramework/Tests/PlayObjectAdmissionTests.cpp) |
| US1.7 | [Scale 1000 mixed objects across 10000 steps follows exact cohort setting removal and admission order oracle](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US1.8 | Restricted ordinary authoring compile and executable GameFrameworkPublicContract (GuideBeacon + ordinary manager) |
| US2.1 | [US2 creation from Prepare Start and Update defers the new lifecycle to the next boundary](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US2.2 | [US2 accepted self and peer removal suppresses later updates and cleans only after outer return](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US2.3 | [US5 returned or thrown update failure after removal keeps Removed with independent provenance](../../Framework/Source/GameFramework/Tests/PlayCloseFailureTests.cpp) |
| US2.4 | [US2 raw native Destroy in a gameplay scope follows logical Ending and duplicate admission](../../Framework/Source/GameFramework/Tests/PlayWorldAccessTests.cpp) |
| US2.5 | [US2 update settings coalesce at the next boundary and preserve lifetime across reenable](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US2.6 | [US2 update settings coalesce at the next boundary and preserve lifetime across reenable](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US2.7 | [US2 cancelling a callback-created pending object invents no lifecycle hooks](../../Framework/Source/GameFramework/Tests/PlayWorldAccessTests.cpp) |
| US2.8 | [US2 accepted self and peer removal suppresses later updates and cleans only after outer return](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US2.9 | [US2 malformed foreign expired and closed World requests never select an unrelated object](../../Framework/Source/GameFramework/Tests/PlayWorldAccessTests.cpp) |
| US3.1 | [US3 visibility restores native content and removal of the selected viewpoint produces an empty view](../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp) |
| US3.2 | [Movement is stable across 30 60 and 120 partitions and zero paused disabled steps do not integrate](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US3.3 | [US3 committed input copies are independent and retained views expire between callbacks](../../Framework/Source/GameFramework/Tests/PlayLookupInputTests.cpp) |
| US3.4 | [US3 qualified synthetic visual loading Ready failure and unavailable states do not alter lifetime](../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp) |
| US3.5 | [US3 headless selected visuals are unavailable without allocating per-object demands](../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp) |
| US3.6 | [US3 visibility restores native content and removal of the selected viewpoint produces an empty view](../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp) |
| US3.7 | [US3 finite unit quaternion and composed matrix checks preserve accepted placement](../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp) |
| US3.8 | [US3 qualified synthetic visual loading Ready failure and unavailable states do not alter lifetime](../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp) |
| US3.9 | [US2 visibility changes preserve eligible updates and cause no lifetime callbacks](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US4.1 | [US2 whole close stops the reverse population before its reverse release pass](../../Framework/Source/GameFramework/Tests/PlayWorldAccessTests.cpp) |
| US4.2 | [US4 twenty headless surface cycles preserve World access identity settings and lifetime](../../Framework/Source/GameFramework/Tests/PlayWorldAccessTests.cpp) |
| US4.3 | [US1 zero and paused time suppress updates while scaled positive time reaches float callback](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US4.4 | [US4 twenty source-preserving session resets create fresh identities and keep old views expired](../../Framework/Source/GameFramework/Tests/PlayWorldAccessTests.cpp) |
| US4.5 | [US4 outgoing population is Ending before manager close and cleanup views cannot create](../../Framework/Source/GameFramework/Tests/PlayCloseFailureTests.cpp) |
| US4.6 | [US2 whole close stops the reverse population before its reverse release pass](../../Framework/Source/GameFramework/Tests/PlayWorldAccessTests.cpp) |
| US4.7 | [Lifetime 100 World changes including same-level reload expire all retained old views without accumulating native ownership](../../Framework/Source/GameFramework/Tests/PlayWorldAccessTests.cpp) |
| US4.8 | [US6 Stop permits Inspect but forbids Find and retained cleanup views expire by epoch](../../Framework/Source/GameFramework/Tests/PlayLookupInputTests.cpp) |
| US5.1 | [US5 false private binding unwinds wrong named factory output without callbacks or lost capacity](../../Framework/Source/GameFramework/Tests/PlayObjectAdmissionTests.cpp) |
| US5.2 | [US5 initial Prepare and Start failures release partial state without Stop for failed Start](../../Framework/Source/GameFramework/Tests/PlayCloseFailureTests.cpp) |
| US5.3 | [US5 initial Prepare and Start failures release partial state without Stop for failed Start](../../Framework/Source/GameFramework/Tests/PlayCloseFailureTests.cpp) |
| US5.4 | [US5 initial Prepare and Start failures release partial state without Stop for failed Start](../../Framework/Source/GameFramework/Tests/PlayCloseFailureTests.cpp) |
| US5.5 | [US5 runtime preparation or Start failure ends only the new instance while peers continue](../../Framework/Source/GameFramework/Tests/PlayCloseFailureTests.cpp) |
| US5.6 | [US5 Stop and Release errors continue peer cleanup and preserve first cleanup failure](../../Framework/Source/GameFramework/Tests/PlayCloseFailureTests.cpp) |
| US5.7 | [Resources every root cap rejects oversized configuration while preserving output](../../Framework/Source/GameFramework/Tests/PlayObjectAdmissionTests.cpp) |
| US5.8 | [US3 input view checks the immutable owner before slot state on another thread](../../Framework/Source/GameFramework/Tests/PlayLookupInputTests.cpp) |
| US5.9 | [US2 self removal during Prepare or successful Start delivers only the required terminal hooks](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US5.10 | [US4 retained close skips native flush after managed hooks complete and retries no author hook](../../Framework/Source/GameFramework/Tests/PlayCloseFailureTests.cpp) |
| US5.11 | [US5 positive delta underflow and overflow reject before manager or object updates and preserve state](../../Framework/Source/GameFramework/Tests/PlayCloseFailureTests.cpp) |
| US6.1 | [US6 plain manager creates finds and removes with no object callback active](../../Framework/Source/GameFramework/Tests/PlayWorldAccessTests.cpp) |
| US6.2 | [US1 automatic hooks see native identity configured placement and one independent lifetime](../../Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp) |
| US6.3 | [US4 same-level replacement expires old views and refuses old references in the fresh scope](../../Framework/Source/GameFramework/Tests/PlayWorldAccessTests.cpp) |
| US6.4 | [US6 foreign and malformed typed references reject without any usable borrow](../../Framework/Source/GameFramework/Tests/PlayWorldAccessTests.cpp) |
| US6.5 | [US6 World lookup rejects idle and wrong thread before inspecting a target](../../Framework/Source/GameFramework/Tests/PlayWorldAccessTests.cpp) |
| US6.6 | [US6 typed result matrix distinguishes pending Ready Ending Expired and live type errors](../../Framework/Source/GameFramework/Tests/PlayLookupInputTests.cpp) |
| US6.7 | [US6 compatible Ready receiver can remove itself through a plain manager borrow](../../Framework/Source/GameFramework/Tests/PlayWorldAccessTests.cpp) |
| US7.1 | Restricted ordinary authoring compile and executable GameFrameworkPublicContract (GuideBeacon + ordinary manager) |
| US7.2 | Both public-entry project tests plus actual managed project probes on Windows and selected MuMu, Debug and Release with separately labeled observability |
| US7.3 | Legacy project tests and real input/content/entry/surface/startup probes |

The existing36-FR proof mapping in the validation contract applies to the implemented source. SC-001/002/003/004/006/007 are covered by the native event, scale, lifetime, failure, cap and movement oracles. SC-005 additionally needs actual surface/capture evidence; SC-008 includes every profile/platform/header/Legacy gate; SC-009 includes ordinary manager operations in both actual projects. Final live evidence is tracked separately and is not upgraded by this mapping.
