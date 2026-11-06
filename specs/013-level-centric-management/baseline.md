# Feature013 pre-source baseline - T004/T005

Status: **T004/T005 passed: 18 Windows and 12 Android selections**. T001-T003 review, explicit
ADR-0026 acceptance and authority synchronization precede capture. No Feature013
native/build/content implementation has been introduced. No Feature012 receipt
is reused as a new-feature observation.

## Source and immutable input identities

The first native attempt captured these identities in
[baseline-inputs.json](../../Saved/Validation/013/Baseline-20261105T145026/baseline-inputs.json):

- Revision: `ad78f6e2ac331baee91cb1cd273bd9c11c504b53`.
- BuildFingerprint: `CED7ECECBBEA4530C4F9DF1FE5CF03962587C920F9FFE9F9BC4B99D5A384E00C`.
- Authored DirtyFingerprint at capture: `408A5795C61AD3F846ABBD5E354BAEF6887913B468565EEC0B87E7CF297B1C94`.
- Module catalog SHA-256: `C2F0A7733A3B23E23BA2DE47C66B65690E7ADD92EE9A3D6D0A4DA0B3083A2012`.
- Validation catalog SHA-256: `9092D0367BD7DAE04A6F3E44FCA8FA0BB23C2E222D0F2327B2E70EEDB064EFAC`.
- Existing resource profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.

All nine initial configuration reports have the same revision/build fingerprint.
Raw reports retain exact authored fingerprints, composition/header/generated
selection hashes, fixture hashes, toolchain, production artifact and include hashes
where those stages executed. Documentation reconciliation may change the authored
fingerprint, not build inputs; no resource allowance was raised.

## Initial Windows native attempt (2026-11-05)

Evidence root: `Saved/Validation/013/Baseline-20261105T145026/`.

| Project | Profile | Debug | Release | Automation |
|---|---|---|---|---|
| Sandbox | Legacy | Passed, 679/679 cases | Passed, 657/657 | Passed, 679/679 |
| Sandbox | PlayObjects | Passed, 679/679 | Passed, 657/657 | Passed, 679/679 |
| Sandbox | LevelStreaming | Passed, 679/679 | Passed, 657/657 | Failed before native build/tests: fixture output write |
| ContentValidation | All three profiles | Not run as a selected baseline | Not run | Not run |

Case totals aggregate registered suites (some coverage is shared), not unique test
cases. All eight passing selections also passed object public compile contracts
and actual compiler-include extraction. Managed Windows solutions build both
applications and CombinedTests exercises both project paths, but this is not
substituted for the missing ContentValidation-selected baseline rows. Production
EXE hashes are in the raw reports; no graphical-production or package-acceptance
observation is inferred from native/headless execution.

- [Legacy summary](../../Saved/Validation/013/Baseline-20261105T145026/Windows-Sandbox-Legacy/summary.json).
- [PlayObjects summary](../../Saved/Validation/013/Baseline-20261105T145026/Windows-Sandbox-PlayObjects/summary.json).
- [LevelStreaming failed summary](../../Saved/Validation/013/Baseline-20261105T145026/Windows-Sandbox-LevelStreaming/summary.json).
- [Fixture failure log](../../Saved/Validation/013/Baseline-20261105T145026/Windows-Sandbox-LevelStreaming/Windows-Automation/generate-cooked-fixtures.log).

The Automation runner reports `[Validation.Content] fixture generation failed`;
its inner error is `[AssetCooker.DataInvalid] output write failed`. The generated
ContentValidation invalid-config technical manifest path is 260 characters for
Automation, versus 255/257 for Debug/Release. Disk D had approximately 126 GB free.
The failed receipt is retained unchanged, not relabelled Passed. Dependent tasks
remained stopped. T004 was retried in a fresh, shorter ignored evidence root,
changing only invocation/output paths, not source/tools/requirements or caps.
The successful retry below resolves this invocation-path failure.

An earlier setup-only attempt (`Baseline-20261105T144929`) failed when the parent
PowerShell process denied dot-sourcing the evidence helper. No runner/native build
started in that attempt. The retry uses process-only ExecutionPolicy Bypass, not
a machine-wide policy change; the native attempt's input record preserves this.

## Completed Windows retry - T004

Fresh evidence root: `Saved/V013/b-4b91ec55/`. All **18/18** required selections
passed, including native execution, object compile contracts and compiler-include
extraction. Each selected project's production artifact and generated composition
are hash-bound in its own receipts. BuildFingerprint/revision remained identical
before/after capture; the original failed attempt remains separately preserved.

| Project | Profile | Debug | Release | Automation |
|---|---|---|---|---|
| Sandbox | Legacy | 679/679 | 657/657 | 679/679 |
| Sandbox | PlayObjects | 679/679 | 657/657 | 679/679 |
| Sandbox | LevelStreaming | 679/679 | 657/657 | 679/679 |
| ContentValidation | Legacy | 679/679 | 657/657 | 679/679 |
| ContentValidation | PlayObjects | 679/679 | 657/657 | 679/679 |
| ContentValidation | LevelStreaming | 679/679 | 657/657 | 679/679 |

- [Input/provenance snapshot and prior-attempt hashes](../../Saved/V013/b-4b91ec55/baseline-inputs.json).
- [Source identity before/after](../../Saved/V013/b-4b91ec55/windows-matrix.json).
- [18 report hashes, artifact/catalog/profile identities and case totals](../../Saved/V013/b-4b91ec55/windows-index.json).
  Index SHA-256: `884ADE089465674D70C3BEB4D50ACCE8CB91456DF0BF7618C21DE21CEC95EDE7`.

T004 is complete. This is the unchanged-source baseline, not delivery of Level-root
behavior or new-feature production/GPU/lifecycle acceptance. T005 remains required
before inventory and Phase 2 source work.

## Android selection and completed T005

The requester explicitly selected `Dùng MuMu này (Recommended)` in response to the
question naming serial `127.0.0.1:16768`, ADB server port `5061`, DeviceKind `MuMu`,
for baseline and requested Phase 1-2 verification. Read-only ADB discovery showed
that transport connected, as well as `emulator-5578`; no implicit transport choice
is made. Discovery is not native/device or APK acceptance.

After Windows passed, all **12/12** Android arm64 Debug/Release selections passed
native execution (628/628 aggregate suite cases per selection), object public
compile contracts, actual compiler-include extraction and production APK inspection:
Sandbox and ContentValidation, each with Legacy/PlayObjects/LevelStreaming. Runs
were serialized. Revision/BuildFingerprint before/after Android capture match the
Windows baseline; unchanged resource/catalog identities are recorded in every row.

Provenance: API 35, ABI list `x86_64,arm64-v8a,x86`, model `ASUS_AI2201_A`, reported
kernel `aarch64`, native bridge `libnb.so`. This is explicit MuMu/native-bridge
evidence, not physical native-arm64 hardware evidence. ADB port 5061 and the selected
serial are preserved in the input/matrix records; per-run reports preserve device
and actual APK hashes. No unobserved production GPU/surface behavior is inferred.

- [Selected device and pre-build identity](../../Saved/V013/b-4b91ec55/android-inputs.json).
- [Android source identity before/after](../../Saved/V013/b-4b91ec55/android-matrix.json).
- [12 immutable report/APK hashes and device/profile/catalog identities](../../Saved/V013/b-4b91ec55/android-index.json).
  Index SHA-256: `FC5029F40A2E5372DB4560072B1A9CA011E8AB38D01D89D4DAE90D5E226BFB81`.

T005 is complete. Physical hardware and an additional OS TERM/INIT mechanism are
not prerequisites in this feature's requested scope. These observations establish
an unchanged Feature012 baseline only; Feature013 foundation/production behavior
still needs fresh source-bound verification after implementation.
