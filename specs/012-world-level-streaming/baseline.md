# Feature012 pre-source baseline — T004

Captured 2026-11-03–04 (Asia/Bangkok), before any Feature012 build/native/vendor input changed. ADR-0025 acceptance and T003 architecture synchronization preceded capture.

- Revision: `29b373bd8dff6feb1b5175763a37b2692ab2c5fb`.
- Native build-input fingerprint: `CED7ECECBBEA4530C4F9DF1FE5CF03962587C920F9FFE9F9BC4B99D5A384E00C` (identical before/after and in all 20 reports).
- Catalog SHA-256: `84D53BF533259DEB51B76D45C59D6FD74C85F717F7C23B5D43D21B485F96A951`.
- Resource profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`; existing 010 profile, no budget increase.
- Full authored dirty fingerprints differ as architecture/review prose was synchronized during capture; build identity deliberately excludes that prose. Raw reports preserve each authored snapshot.

| Platform | Profile | Project | Configurations | Build/header | Native execution |
|---|---|---|---|---|---|
| Windows | Legacy | Sandbox | Debug/Release/Automation | Passed | Passed: 549/527/549 cases |
| Windows | Legacy | ContentValidation | Debug/Release/Automation | Passed | Passed: 549/527/549 cases |
| Windows | PlayObjects | Sandbox | Debug/Release/Automation | Passed | Passed: 549/527/549 cases |
| Windows | PlayObjects | ContentValidation | Debug/Release/Automation | Passed | Passed: 549/527/549 cases |
| Android | Legacy | Sandbox | arm64 Debug/Release | Passed | Open: no selected device |
| Android | Legacy | ContentValidation | arm64 Debug/Release | Passed | Open: no selected device |
| Android | PlayObjects | Sandbox | arm64 Debug/Release | Passed | Open: no selected device |
| Android | PlayObjects | ContentValidation | arm64 Debug/Release | Passed | Open: no selected device |

All Windows native/header selections passed. Android built the production APKs and native suite inventory, passed public positive/negative compile contracts and actual compiler-include extraction, then stopped at the explicit device-selection gate. Their raw runner status remains **Failed** for that missing execution prerequisite; it has not been rewritten to Passed. The T004 build/header baseline is complete with device observations explicitly Open.

Availability: Windows MSVC and pinned Android/JDK/SDK/NDK tools were present; production binaries/APKs were generated and hash-bound in receipts. Current ADB inventory has no connected selected device. Native graphical production, physical-device, real-fence and surface observations are **Open**, not inferred from compilation or historical Feature011 evidence.

- [Immutable baseline summary and per-report hashes](../../Saved/Validation/012-phase1-baseline/4fcbf1506d294799b83636d76f49251e/baseline-summary.json).
- [Before graphs for compatibility comparison](../../Saved/Validation/012-phase1-baseline/4fcbf1506d294799b83636d76f49251e/graphs-before.json).
- [Source before](../../Saved/Validation/012-phase1-baseline/4fcbf1506d294799b83636d76f49251e/source-before.json) / [after](../../Saved/Validation/012-phase1-baseline/4fcbf1506d294799b83636d76f49251e/source-after.json).
- [Device availability](../../Saved/Validation/012-phase1-baseline/4fcbf1506d294799b83636d76f49251e/android-device-availability.txt).
- [Exact serialized capture driver](../../Saved/Validation/012-phase1-baseline/4fcbf1506d294799b83636d76f49251e/run-baselines.ps1).

Reproduction: for each Legacy/PlayObjects profile and both projects, run `Tests/Validation/run-validation.ps1 -Platform Windows -Configuration All -Scope Native` and then the Android equivalent, supplying `-Project`, `-CompositionProfile` and a fresh ignored output directory. Android execution additionally needs an explicitly selected connected device. Rebuild first; do not reuse a stale HEAD/catalog receipt. Runs are serialized because host tool/output roots can be shared.

Generated logs/receipts remain ignored under Saved/Validation. The summary indexes actual receipts; it is not a claim that Feature012 streaming behavior or final acceptance exists.
