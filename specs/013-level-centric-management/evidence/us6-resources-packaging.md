# US6: post-migration packages and resource workloads

T090-T092 Windows/MuMu/package/resource and P1 native/profile/fixture observations
pass. Full P2/final acceptance is not implied.

Both production projects now select schema-3 Level-root data. Actual World source
files/Common/leaf identities are retained; migration provenance is in
[migration.md](migration.md). The production games use the checked manager and
explicit AssetIds in Level-root mode, retain session score/cycle state and rebind
World-owned references after opens. Old World-root fixture compatibility is explicit;
eager Legacy/PlayObjects factories remain separate.

Windows Debug native/header/include verification passes 787/787 aggregate cases
through `Tests/Validation/run-validation.ps1` (`Saved/V013/p7/windows-debug/`).
The combined graph builds both actual applications and both real-codec checkers.
Production execution is separately captured by
`Tests/Integration/level-streaming-production-windows.ps1`, with actual D3D12
applications and hidden native windows, graceful close and retained native handles.

| Windows application | Stream cycles | Fresh Worlds | Main / stream assets | Historical tuples | Result |
|---|---:|---:|---:|---:|---|
| Sandbox | 120 | 12 | 2 / 2 | 81 | Passed |
| ContentValidation | 120 | 12 | 2 / 2 | 81 | Passed |

Each workload performs 11 ordinary main replacements among 120 stream cycles.
Per-World player identity stays stable, each replacement has a new World/player,
session score increases and a recent terminal token remains observable after open.
The observer correlates bounded cycle/target messages rather than increasing the
192-byte gameplay diagnostic allowance. Synthetic assessor fixtures are recorded
separately and are never substituted for these real workloads.

Each real application observes two held packet leases, a submitted/completed gap,
native pending-fence retain/discard resolution, and a 9 MiB upload progressing
over two frames under the unchanged 8 MiB/frame allowance. The real native fence
probe reports `nativePending=1;retained=1;discardResolved=1`; the upload reports
`partialPending=1;finalResident=1`. Service high-water values and sampled memory/
timing records are in the raw logs/measurement arrays, not total-process heap or
frame-rate guarantees.

Final trim retains one main definition, one visual claim/tuple/mesh/material and
no prepared data or GPU retirement. Retained asset IDs are checked against each
actual package manifest; neither the asset name Common nor one shared texture
assumption is used:

| Project | Final main | Mesh / material | Texture set | GPU allocated |
|---|---|---|---|---:|
| Sandbox | 0b839850-8d84-43fd-8b42-c08474602512 | 71b70d5a-30b8-49dc-bb48-97cc3c300001 / 71b70d5a-30b8-49dc-bb48-97cc3c300003 | empty | 17039360 bytes |
| ContentValidation | 85d7f6ca-ed15-4dd7-930d-c034675d8e7b | 4f649258-f969-451e-96b9-e7b7f3100001 / 4f649258-f969-451e-96b9-e7b7f3100003 | 4f649258-f969-451e-96b9-e7b7f3100002 | 17104896 bytes |

Both finish with three lower-service scopes, one definition demand/request, zero
plan bytes and zero retiring bytes, matching the explicit main-only fixture.
Raw report/log/build/manifest identities are under
`Saved/V013/p7/production-windows-final/`. The final observed native BuildFingerprint is
`F2BDA9479C6331DFC6F72DB9A2F027B00C00D266B94FDF72961B04C905533448`.
The resource profile stays
`7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.

No before/after implementation extension hooks are registered.

## Final P1 matrix and artifact reconciliation

| Selection | Configuration / project scope | Passed aggregate cases |
|---|---|---:|
| Windows LevelStreaming | Debug / combined graph, both applications | 787/787 |
| Windows LevelStreaming | Release / combined graph, both applications | 765/765 |
| Windows LevelStreaming | Automation / combined graph, both applications | 787/787 |
| Android LevelStreaming | Debug/Release, Sandbox and ContentValidation | 714/714 each (4 selections) |
| Windows Legacy / PlayObjects | Debug, combined graph builds both applications | 787/787 each (2 selections) |
| Android Legacy / PlayObjects | Debug, both projects | 714/714 each (4 selections) |

All 13 native selections and both fixture inventories pass: Windows 18/18 and
Android 18/18 checks. Counts overlap combined/lower suites and do not represent
unique cases or line/branch coverage. Both compiler/public-header contracts and
actual include traces pass. Old-profile Debug selections exercise both graphs and
both projects after schema-3 migration. The full 30-configuration shipping matrix
remains a later final gate after P2, rather than being claimed from these P1 rows.

`Saved/V013/p7/final-index.json` binds all 15 validation reports, all three
production reports/four application workloads, raw logs, compile-contract artifacts,
actual binary/APK/manifest/include hashes and current source/profile/catalog identity.
The reconciliation verified current suite and production artifacts against the
reports and the frozen F2 native fingerprint; it did not relabel older receipts.

- Index SHA-256: `A5BBB6ECC91492BB4A1A888D40A4861320C42B8693EC531804D2C964AAEE7D8B`.
- Native BuildFingerprint: `F2BDA9479C6331DFC6F72DB9A2F027B00C00D266B94FDF72961B04C905533448`.
- Module catalog SHA-256: `9DF4C3D9FFDB2147077D5C7C2F40B26A05170E0E4A1F0449F500D39E4118DBB7`.
- Validation catalog SHA-256: `52434150DA55E138E61767D5727D840760FDD649798F9128FEE22D7635F1B12E`.
- Reconciliation log: `Saved/V013/p7/final-reconciliation.log`.

Authored task/document reconciliation changes the dirty fingerprint without
changing the native BuildFingerprint. Original Content files were rechecked
unchanged after all migration/build activity: Sandbox 35, ContentValidation 29.

## MuMu production and APK observations

All four post-migration Android native Debug/Release selections pass 714/714
aggregate cases, with ordinary/header/include checks and actual production APK
inspection. Each package has manifest schema 2, five Level roots, 32 catalog assets,
two shader recipes and zero WorldDocument records, including never-loaded manual
targets and their complete closure.

Both actual Debug applications execute the same 120-cycle/12-World/81-tuple mixed
workload on the selected MuMu. They each observe two held packet leases, actual
native pending-fence retain/discard resolution and a 5 MiB upload progressing over
two frames under the unchanged 4 MiB/frame Android allowance. Final main/mesh/
material/texture bindings match the Windows table; GPU allocated is 8405232 bytes
for Sandbox and 8405776 for ContentValidation, with zero retiring/prepared bytes.

The harness requests two actual Foundation RenderTargetChange unload/load actions
and observes surface generations 1 and 2 with per-World identity preserved. These
runs record `PreparingObserved=false`; no real preparation-time surface observation
is fabricated. Lower-owned T079 preparation/surface ordering tests are separate.
Actual session-reset/full preparation lifecycle acceptance remains a later final
checkpoint. OS window loss and physical hardware are not claimed or required here.

Device: serial `127.0.0.1:16768`, ADB server 5061, model ASUS_AI2201_A/API35,
ABI list `x86_64,arm64-v8a,x86`, reported kernel `aarch64`, native bridge `libnb.so`.
This is emulator/native-bridge execution. Source/APK/log/fence/surface provenance
is in `Saved/V013/p7/production-android-Sandbox-final/report.json` and
`production-android-ContentValidation-final/report.json`.

Historical `windows-debug/`, `production-windows/` and the initial Sandbox Debug
Android report bind the earlier DEF4 snapshot. A final whitespace normalization
changed the native input fingerprint; its old receipt was correctly rejected
before Android capture. The affected builds/workloads were rerun on F2. Earlier
reports/failed launch attempts remain historical rather than relabelled current.
