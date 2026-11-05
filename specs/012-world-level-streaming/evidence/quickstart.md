# Phase 8: Quickstart and production execution

- Date: 2026-11-05; T110 selected Windows/MuMu execution complete.
- All receipts use native BuildFingerprint
  `E2614AC3DECEE231DEB26A5F61A975ABF2925DBC24FB7391F3B8BF0FCC54AA5B`.
- Physical hardware and OS native-window TERM/INIT remain **unobserved**, outside
  the [owner-approved Windows/MuMu scope](../contracts/validation-contract.md#accepted-verification-scope-2026-11-05).
  They are not claimed Passed or replaced by another event mechanism.

## Executed recipes

| Recipe | Actual evidence / disposition |
|---|---|
| Source/tool/default/alternate/invalid config/identity | Registered WorldLevelStartup and WorldLevelCooker fixtures pass for both projects; host schema/authoring/codec suites also pass in the final native matrix. |
| Saved startup/additive/selective close/whole travel | Both real project factories and independent cooked content execute in CombinedTests; initial publication, persistent identity and exact managed cleanup assertions pass. |
| Preload/activate/discard/hide/show | Both actual project suites and native/GF/SceneFramework tests pass zero-constructor preload, retained config, minimum target receipts, exact update/lifecycle and extraction gates. |
| Recovery/unsafe close/worldless/late completion/reset | Native fault/access/request/source/budget suites pass, including certified versus retained cleanup and explicit retry. No unsafe close is reported removed. |
| Real shared resources/fences/upload/final trim | Four production workloads below pass 120 cycles / 81 combinations, two held packets, actual incomplete fence/upload witnesses and the exact Common final set. |
| Surface during play | All four workloads observe qualified Common on surfaces 1 and 2 without changing its identity. Windows targets the actual The Forge window; MuMu uses Foundation RenderTargetChange. |
| Reset during preparation and clean shutdown | Eight supplementary reset/surface captures below certify checked old-session shutdown while worldless, fresh session/domain after reset, or same session after surface reload, and final graceful shutdown. |

[Windows native/fixtures](native-windows.md) and [Android native/fixtures](native-android.md)
record 30 native selections / 19,626 case executions and 15/16 registered fixture
checks. The production runs below occur after both native/compiler matrices.

## Primary production receipts

| Platform | Project | Result | Receipt |
|---|---|---|---|
| Windows | Sandbox | Passed; 120 cycles / 81 combinations | [Windows report](../../../Saved/Validation/012p8-final2/production/windows/report.json) |
| Windows | ContentValidation | Passed; 120 cycles / 81 combinations | [Windows report](../../../Saved/Validation/012p8-final2/production/windows/report.json) |
| Android / MuMu | Sandbox | Passed; 120 cycles / 81 combinations | [MuMu report](../../../Saved/Validation/012p8-final2/production/android-sandbox/report.json) |
| Android / MuMu | ContentValidation | Passed; 120 cycles / 81 combinations | [MuMu report](../../../Saved/Validation/012p8-final2/production/android-contentvalidation/report.json) |

Windows's real upload probe spans 2 frames with 9437184 buffer bytes and an
8388608-byte frame allowance; MuMu spans 2 frames with 5242880 bytes and a
4194304-byte allowance. Both backends report partialPending=1/finalResident=1.
Fence probes independently report nativePending=1, retained=1 and discardResolved=1.
These are actual backend observations, not a packet-lease return or mock serial.

## Preparation-time lifecycle receipts

The normal workload's Android PreparingObserved flag is false on this warm run:
the controller missed that short interval. It is **not** credited as a preparation
surface event. Separate captures preseed the existing diagnostic action before
the first Update, while startup has no published World:

| Platform / project | Reset during preparation + graceful exit | Surface during preparation + graceful exit |
|---|---|---|
| Windows / Sandbox | [Passed](../../../Saved/Validation/012p8-final2/lifecycle/Windows-Sandbox-preseed/report.json) | [Passed](../../../Saved/Validation/012p8-final2/lifecycle/Windows-Sandbox-preseed-surface/report.json) |
| Windows / ContentValidation | [Passed](../../../Saved/Validation/012p8-final2/lifecycle/Windows-ContentValidation-preseed/report.json) | [Passed](../../../Saved/Validation/012p8-final2/lifecycle/Windows-ContentValidation-preseed-surface/report.json) |
| MuMu / Sandbox | [Passed](../../../Saved/Validation/012p8-final2/lifecycle/Android-Sandbox-preseed/report.json) | [Passed](../../../Saved/Validation/012p8-final2/lifecycle/Android-Sandbox-preseed-surface/report.json) |
| MuMu / ContentValidation | [Passed](../../../Saved/Validation/012p8-final2/lifecycle/Android-ContentValidation-preseed/report.json) | [Passed](../../../Saved/Validation/012p8-final2/lifecycle/Android-ContentValidation-preseed-surface/report.json) |

Reset captures require successful finalization of session 1 with worldId=0 and no
session-1 World Ready, followed by session 2 Ready in a fresh object domain,
another complete 120-cycle workload and graceful shutdown. This certifies checked
shutdown/drain during preparation; it does not invent an individual Cancelled
operation message that the reset trace does not emit. Surface captures require
successful RenderTargetChange unload with worldId=0, then Ready in the unchanged
session, a full workload and clean exit. Windows archives entry-lifecycle.json;
Android correlates native lifecycle JSON. Android Back is sent only to the selected
app display; force-stop is fallback cleanup, not evidence of graceful shutdown.

## Reproduction, audit and failed attempts

Use the authored [quickstart commands](../quickstart.md) and registered production
scripts. The exact serialized drivers are [final matrix](../../../Saved/Validation/012p8-run-final2.ps1),
[production](../../../Saved/Validation/012p8-run-production.ps1),
[preseed reset](../../../Saved/Validation/012p8-run-preseed.ps1) and
[preparation surface](../../../Saved/Validation/012p8-run-preparing-surface.ps1).
Supplementary drivers consume matching registered build receipts and use existing
host diagnostic controls; they do not bypass native/header/ownership suites.

The repeatable preseed mechanism is JETENGINE_LIFECYCLE_ACTION=reset:<nonce> or
surface:<nonce> before Windows launch, and debug.jetengine.lifecycle_action with
the same value before MuMu launch. Enable the existing level/input probe flags,
capture the PID's complete native log, await the appropriate session/Ready/final
barriers and native graceful shutdown, then restore every environment/property.
No source/toolchain/profile alteration or synthetic source content is involved.

The first Windows production attempt completed native cleanup but the old
PowerShell process object lost ExitCode. Holding its handle early fixed that;
zero/nonzero exit-code self-tests and the entire final2 native matrix pass. Earlier
native receipts are preserved and not borrowed for this snapshot. Initial
supplementary captures remain Inconclusive: they waited for an already-missed
preparation interval or required an unpromised Cancelled log row. The preseed
captures use correlated checked-finalization evidence instead. A shell quoting
error started no capture; it is not a test result. The ignored audit driver's
Measure-Object/hashtable error was corrected without modifying authored inputs or
rerunning/rewriting passing native reports.

[Audit](../../../Saved/Validation/012p8-final2/audit.json) verifies all native
sources/receipts, 5,490 archived executable/package/fixture bindings (506 unique
files), compiler include artifacts, both platform fixture inputs, primary logs
and eight lifecycle captures. [Timings/memory](performance-memory.md) states exact
counter versus sampled-maximum limits. No OS-window-loss, physical GPU, visual
pixel inspection or race/thermal claim is inferred. [Feature closure](../closure.md)
uses the requester's explicit acceptance of Windows/MuMu and these actual receipts,
not a claim that previously unobserved events happened.
