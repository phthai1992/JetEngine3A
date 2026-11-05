# Phase 8: Android arm64 on MuMu

- Date: 2026-11-05.
- T109: **Passed — 12 selections, 7,536/7,536 case executions; 16/16 fixtures**.
- This is emulator execution of compiled arm64 code, not physical-device evidence.

## Device and compiler provenance

The user selected MuMu. Every native row executes against explicit serial
`127.0.0.1:16768`, ADB server 5061, DeviceKind=MuMu. Receipts report API35,
ASUS_AI2201_A, ABIs `x86_64,arm64-v8a,x86`, native bridge `libnb.so` and kernel
`aarch64`. These facts do not turn the emulator into physical arm64 hardware.
The authored graph selects Android NDK/Clang and arm64-v8a; exact compiler/version
and toolchain hashes are included in each build receipt.

## Native/header/package matrix

Every selection passes the full applicable native inventory, public compile
contracts, actual compiler include verification and project/profile APK inspection.
Host-only source parser/content-check exclusions remain explicit, not silently
executed as Android tests or borrowed from Windows.

| Project | Profile | Debug | Release |
|---|---|---|---|
| Sandbox | Legacy | [628/628](../../../Saved/Validation/012p8-final2/ASN/Android-Debug/report.json) | [628/628](../../../Saved/Validation/012p8-final2/ASN/Android-Release/report.json) |
| ContentValidation | Legacy | [628/628](../../../Saved/Validation/012p8-final2/ACN/Android-Debug/report.json) | [628/628](../../../Saved/Validation/012p8-final2/ACN/Android-Release/report.json) |
| Sandbox | PlayObjects | [628/628](../../../Saved/Validation/012p8-final2/ASP/Android-Debug/report.json) | [628/628](../../../Saved/Validation/012p8-final2/ASP/Android-Release/report.json) |
| ContentValidation | PlayObjects | [628/628](../../../Saved/Validation/012p8-final2/ACP/Android-Debug/report.json) | [628/628](../../../Saved/Validation/012p8-final2/ACP/Android-Release/report.json) |
| Sandbox | LevelStreaming | [628/628](../../../Saved/Validation/012p8-final2/ASL/Android-Debug/report.json) | [628/628](../../../Saved/Validation/012p8-final2/ASL/Android-Release/report.json) |
| ContentValidation | LevelStreaming | [628/628](../../../Saved/Validation/012p8-final2/ACL/Android-Debug/report.json) | [628/628](../../../Saved/Validation/012p8-final2/ACL/Android-Release/report.json) |

[Android fixtures](../../../Saved/Validation/012p8-final2/fixtures/Android/Android-Debug/report.json)
pass 16/16: boundary/ownership/ordinary-header negative controls, generated-output
isolation, evidence protocol, module contracts, math governance, Android
prerequisites/GPU preset and package checks. Windows-only cooker/startup fixtures
are separately recorded in [Windows evidence](native-windows.md).

## Source/artifact binding and reproduction

- Revision: `f8e196323703ada371b473534283df88d1199c0b`, existing dirty tree preserved.
- BuildFingerprint: `E2614AC3DECEE231DEB26A5F61A975ABF2925DBC24FB7391F3B8BF0FCC54AA5B`.
- Catalog SHA-256: `C2F0A7733A3B23E23BA2DE47C66B65690E7ADD92EE9A3D6D0A4DA0B3083A2012`.
- Unchanged resource-profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
- [Source snapshot](../../../Saved/Validation/012p8-final2/Android-source.json).
- [2,160 artifact bindings / 244 archived files](../../../Saved/Validation/012p8-final2/Android-artifact-bindings.json)
  checked against archived bytes; original native reports remain immutable.
- [Executed driver](../../../Saved/Validation/012p8-run-matrix.ps1), Android then
  AndroidFixtures stages, uses the registered runner without SkipBuild.

Windows and Android share native BuildFingerprint, not acceptance results.
Authored prose changes explain differing complete dirty fingerprints. All 12 APK
selections are independently built/inspected. Native tests are headless: real
GPU/fence/surface and full feature closure require their separate observations.
