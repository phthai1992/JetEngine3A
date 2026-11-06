# Feature013 foundation verification - T020 complete

Task Phases 1-2 (T001-T020) are complete in the requested Windows/MuMu scope.
This records technical foundations, not Level-v2/manager or whole-feature acceptance.
The unchanged-source baselines are [separate](baseline.md). Incremental checkpoints
below are historical; final source-bound acceptance is recorded at the end.

## T009 public/native value contracts

`Tests/Architecture/verify-object-access-contracts.ps1 -Platform All` passed after
the new tagged values/default-compatible callback declarations. Logs under
`Saved/V013/t009-headers/` contain each ordinary/public-header positive and intended
authority/ownership rejection for MSVC and Android NDK Clang. Header compilation
is not runtime behavior evidence.

## T010 operational native driver

The staged native suite was compiled/linked before driver behavior was implemented.
Its real execution reported **122/124**, failing the two Level-root behavior cases;
the isolated `content-history-world-reset` probe also exited 1 at old-token lookup.
See `Saved/V013/t010-red/{native-red.log,history-red.log,red-results.json}`. Neither
failure is a passing observation or a compile-rejection substitute.

The implemented driver dispatches qualified opening/finish callbacks, validates
the main/initial descriptor before old close, retains exact root/attempt during
cancellation/retry, opens a fresh World and preserves explicit legacy World/eager
defaults. Fixed-slot stream preparation carries the Level-root tag without a fake
World AssetId. It decodes no Framework schema. A minimal default-compatible kind/
asset qualifier was added to the existing queue's WorldRequest seat so accepted
opens enter the same ledger; no second pool or World-reset history fix is introduced
before T017.

- Windows Debug native-only suite: **124/124**, including old eager/World-root and
  the new lower-owned callback fixtures; `Saved/V013/t010-green/native.log`.
- Android arm64 Debug: generated native graph and compiled JetEngineRuntimeTests
  with NDK Clang, including the driver/fixtures;
  `Saved/V013/t010-android-compile/{generate.log,build.log}`.
- Android execution and whole changed-source profile/header/include receipts still
  require the later foundation checkpoint. This compile is not a device pass.
- The existing reset-history regression remains isolated and intentionally red
  until T017; normal native suites do not report it as a passed case.

T010 proves an operational generic seat, not production shared provider/codecs,
unrestricted AssetId admission, the manager or two concrete project proofs.

## T011/T012 leased-provider and setup checkpoint

Windows Debug GameFrameworkTests passed **100/100**, including factory-through-
ContentSessionLease root/stream/finish/cancellation/memory qualification and retained
releaseReady cases, before any project harness ran. Four separate host/native setup
smokes passed afterwards. Android arm64 compiled the provider suite and both native
harnesses. Logs: `Saved/V013/t011-t012/`. Harness source files preceded registration;
no test/prototype source or target is linked into shipping libraries/applications.
This is a seam/setup checkpoint only; the real independent behavior proofs remain
T013-T016, and T020's changed-source receipts remain pending.

## T013-T018 proof/history/observation checkpoints

[Two actual consumer proofs](prototypes.md) passed before shared history/value
work. Both independent v1 providers and their prepared zero-kind-4 catalogs execute
real project game/codec construction; their host/native receipts are separate.

After the ledger fix, Windows native tests passed **126/126** and the original
isolated history-reset probe changed from its recorded failure to success.
Session-only terminal retention, pending cancellation/eviction, kind/asset and
non-rebinding cases are ordinary registered tests, not hidden expected failures.
Android arm64 compiled the same suite (`Saved/V013/t017/`).

Copied Level/main-Level/root/operation observations were exercised through actual
game callbacks and factory/lease forwarding. Windows GameFrameworkTests passed
**101/101**; Android arm64 compiled the suite (`Saved/V013/t018/`). Existing World
identities/defaults and ordinary-header dependency roots retain their meanings.
These increments do not replace T020's final source-bound native/profile matrix.

## T019 integrated registration checkpoint

The initial module-boundary rejection of TestSupport in Private proof files was
resolved by separating owning Tests hosts from project-private providers/witness
headers. No checker or shipping dependency was broadened. Both static compiler
graphs and Foundation positive/negative fixtures pass; every source is present and
module/validation suite inventories match (43/35 targets, 26/19 native suites).

The real runner's new entry-preparation step passed with both real-codec packages.
Windows Debug LevelStreaming passed **708/708**, including **127/127** native and
**101/101** framework cases, both independent proofs, public-header contracts and
actual compiler includes. Native coverage now also observes certified plan-release
errors separately from releaseReady. [Integrated report](../../Saved/V013/c019/Windows-Debug/report.json)
SHA-256: `E385CFD765B235A242DA38F1EB146239AA0329A66D94CCBFEBBF59BD74FAB793`.
All registered changed sources compiled on Android arm64 after the source split
(`Saved/V013/t019-android-compile/`). T020 remains open until the complete matrix
and final source/catalog/profile bindings exist.

## Final same-source matrix - T020 (2026-11-06)

All required foundation selections passed through `Tests/Validation/run-validation.ps1`,
serialized Windows first, then Android on the explicitly selected MuMu. No source
or build input changed during capture; documentation-only reconciliation changes
the authored dirty fingerprint, not the native build fingerprint. Native scope
includes both real v1 entry proofs, root/provider/history tests, ordinary/public
header contracts, actual compiler includes and eager/World-root regressions.

| Platform | Projects | Profiles | Configurations / aggregate cases per selection | Result |
|---|---|---|---|---|
| Windows | Sandbox and ContentValidation | Legacy, PlayObjects, LevelStreaming | Debug 708/708; Release 686/686; Automation 708/708 | 18/18 selections Passed |
| Android arm64 on MuMu | Sandbox and ContentValidation | Legacy, PlayObjects, LevelStreaming | Debug 649/649; Release 649/649 | 12/12 selections Passed |
| Windows fixtures | Selected Sandbox / LevelStreaming | All applicable registered script checks | 15/15 checks | Passed |
| Android fixtures | Selected Sandbox / LevelStreaming | All applicable registered script checks | 16/16 checks | Passed |

Counts aggregate registered suites and include overlapping lower/combined cases;
they are not unique test counts or a line/branch coverage percentage. All native
selections pass public contracts/actual includes; all 12 Android rows also pass
actual production APK inspection. Host-only suites have their declared Android
NotApplicable rules, never an invented device pass.

### Final identities and immutable receipts

- Revision: `ad78f6e2ac331baee91cb1cd273bd9c11c504b53` plus the authored changes.
- BuildFingerprint before/after:
  `88223A5696A9CE63D529D65A6ADCC8142B91D9A89961261BA64A477842BAB83E`.
- Module catalog SHA-256:
  `8333F7676633ED4297C8743AE90743F7DB21540FB5EDEB2237D23B7D8AF0FACE`.
- Validation catalog SHA-256:
  `469970FA29A2B379D53B6AE3DEB1EA45F3023F25BACFCCB44CC8C1CA575F7F75`.
- Unchanged resource-profile SHA-256:
  `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
- [Frozen input, baseline and pre-extraction proof bindings](../../Saved/V013/f-beb1fe1f/foundation-inputs.json).
- [Source identity before/after and matrix result](../../Saved/V013/f-beb1fe1f/foundation-matrix.json).
- [30 native + two fixture report hashes, profiles/catalogs, artifacts, includes and APK/device bindings](../../Saved/V013/f-beb1fe1f/foundation-index.json).
  Index SHA-256: `1E79FFE21D66FCBB27DBDFE901D5A5AC467FBFD958325DE25076DC4B8F9D4BA7`.

The final audit checked all 30 unique project/profile/configuration native rows,
both fixture results, source identity, current input hashes, catalog/resource
identities and all required proof/header/include/package statuses. Both independent
real-codec proof packages are freshly prepared by the runner for each selection;
they contain zero kind-4 records and execute through the real application lease.
The original history-reset red probe is now also an ordinary passing regression.

MuMu provenance remains serial `127.0.0.1:16768`, ADB server 5061, API35, ABI list
`x86_64,arm64-v8a,x86`, reported kernel `aarch64`, native bridge `libnb.so`, model
`ASUS_AI2201_A`. This is emulator/native-bridge execution, not physical hardware.

### Delivered boundary and remaining scope

Delivered: accepted authority/baselines, operational generic native Level-root
callbacks/fresh opening, exact leased-provider forwarding, two project-owned real
v1 proofs, one session-wide bounded history, copied explicit observations and
source/suite/header/preparation integration on both compiler graphs. Existing
identity layouts, owners, Forge boundaries and aggregate caps are retained.

Not delivered by these phases: production Level-v2 source/INI/manifest/schema and
shared provider extraction, the ordinary PlayLevelManager/exact manager invocation
policy, unrestricted/reusable dynamic AssetId admission, source migration or final
mixed production/GPU/surface acceptance. Fixed proof entries and passing old-mode
regressions are not those later observations. T021-T110 remain open. No physical
device or extra OS TERM/INIT mechanism is claimed. Extension hooks are absent;
checklist markers and accepted predecessor decision bodies are unchanged.
