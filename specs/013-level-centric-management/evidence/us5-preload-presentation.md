# US5: retained preload and independent presentation

Phase 8 T093-T100 is complete: 8/8 selected tasks are checked after current-source
Windows/MuMu verification. Whole-feature acceptance and the final production/
lifecycle matrix remain Phase 9; T101-T110 are not completed by this checkpoint.

## Implementation disposition

The existing queue, WorldContext, LevelContentSession/PreparedLevel, manager and
native visibility gate already implement the required behavior after Phases 1-7.
New behavior tests were built and executed before considering production changes.
No runtime rewrite, second queue/pool, capacity increase or new dependency was
needed for T096-T098. Both production games already route W/S/Space/A/D through
the manager in Level-root mode; T099 adds real-factory integration observations
alongside the unchanged explicit World-root compatibility path.

## Observed contracts

- Dynamic AssetId preload creates no native/gameplay population. Loaded has no
  manager instance view; activation uses the retained preparation without polling
  the provider again. Evicting its terminal token leaves its owner/charge intact.
- Four retained owners block a fifth preparation, including while cancellation
  awaits acknowledgement. Minimum Loaded joins pending Active, never demotes
  Active and rejects pending unload. A new Active intent waits for certified
  discard before preparing fresh data. Failed data retries only on explicit intent.
- The real SceneFramework constructor-only codec decodes once per preparation.
  Discard runs its config destructor once without construction; activation uses
  that same decoded value once, then releases the charged config. Actual held IO
  retains lower-service bytes until cancellation completes, with zero constructors.
- Manager preload/status/lookup/discard/minimum-target results match for game and
  object issuers. Expired invocation values and cleanup calls reject. Visibility
  queues a later boundary and preserves a visible/hidden member pair while both
  continue Update, without extra lifecycle calls.
- Sandbox and ContentValidation use real codecs, real game factories and manager
  input actions in direct-Level mode. Preparation/discard preserve three members
  and one draw; activation adds one member/draw. Hide/show changes extraction
  2 -> 1 -> 2, preserves World identity and exact update census, and closes each
  of the four final members once. Legacy World-root cases remain separate.

These native extraction observations do not claim a new real GPU workload or
surface/reset acceptance. Those are separately required in T105-T107.

## Focused execution and historical attempts

Under `Saved/V013/p8/`, focused Windows Debug results are runtime 147/147,
GameFramework 117/117, SceneFramework 15/15 and combined real consumers 198/198.
All new sources extend already registered suites; no absent source was registered.
The requirements checklist stays read-only at 16/16. Ignore coverage already
contains the actual generated C++/Python/host outputs; no new ignore was needed.

`tests-first-build.log` records an incorrect local MSBuild target name;
`tests-first-build2.log` records a test-construction overload correction. Neither
is behavior-red evidence. `tests-first-JetEngineRuntimeTests.log` records a test
double reporting charged bytes without its reservation; correcting the double's
existing 4 MiB reservation yields `native-green.log` 147/147. The production code
was unchanged during these fixes. Scene/manager/consumer behavior passed on first
execution of its buildable probes; no artificial failing behavior is claimed.

## Current-source checkpoint

The ordinary validation runner passes all 13 selected native runs and both
registered platform fixture inventories. Windows solutions build both actual
projects; Android selects each project's application/APK explicitly.

| Selection | Native result |
|---|---:|
| Windows LevelStreaming Debug / Automation, both projects | 797/797 each |
| Windows LevelStreaming Release, both projects | 775/775 |
| MuMu LevelStreaming Debug / Release, Sandbox and ContentValidation | 724/724 each, four runs |
| Windows Legacy / PlayObjects Debug, both projects | 797/797 each, two runs |
| MuMu Legacy / PlayObjects Debug, Sandbox and ContentValidation | 724/724 each, four runs |
| Windows / Android fixtures | 18/18 checks each |

Public-header compile contracts and actual compiler include evidence pass on both
graphs, including manager access/candidate/cleanup, old World-root/Level-v1,
direct-root/open/dynamic-slot, source/migration/cooker and resource-bound tests.
All eight Android native selections also pass inspection of their actual APKs.
These are phase-scoped native/package/fixture observations; the full 30-selection
matrix, new real GPU workloads and final lifecycle/performance reconciliation
remain T103-T109.

Current reports and their raw logs are under `Saved/V013/p8/`:

- `windows-final/Windows-{Debug,Release,Automation}/report.json`;
- `android-{Sandbox,ContentValidation}/Android-{Debug,Release}/report.json`;
- `regression-windows-{Legacy,PlayObjects}/Windows-Debug/report.json`;
- `regression-android-{Legacy,PlayObjects}-{Sandbox,ContentValidation}/Android-Debug/report.json`;
- `fixtures-{Windows,Android}/{Windows,Android}-Debug/report.json`.

`checkpoint-index.json` binds all 15 reports, raw logs, native/production artifact
hashes, compiler artifacts/includes, selected device and immutable catalog/profile
identities. Reconciliation also checks every reported cooked input against its
actual file; no earlier Phase 7 receipt is counted as current evidence.

- Index SHA-256: `4D6BA09EACC183F443DDF7E421B1BB6A3731544DA4521D2463DA23AEB789BB0C`.
- Native BuildFingerprint: `158CDCF164AF568D4FDA60F19399F3C18DF72E35B0DCFAC7EE55F3027619ACF4`.
- Module catalog SHA-256: `9DF4C3D9FFDB2147077D5C7C2F40B26A05170E0E4A1F0449F500D39E4118DBB7`.
- Validation catalog SHA-256: `52434150DA55E138E61767D5727D840760FDD649798F9128FEE22D7635F1B12E`.
- Unchanged resource profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
- Successful reconciliation: `Saved/V013/p8/final-reconciliation2.log`.

The first index attempt (`final-reconciliation.log`) stopped because script-only
fixture records have check counts rather than native CaseCount fields. Correcting
the ignored index helper's counting leaves original reports and all native inputs
unchanged. The successful reconciliation distinguishes fixture checks from cases.
Subsequent authored-prose/task reconciliation changes the dirty fingerprint, not
the frozen native BuildFingerprint. No native source edit followed the checkpoint.

MuMu provenance: serial `127.0.0.1:16768`, ADB server 5061, ASUS_AI2201_A/API35,
ABI list `x86_64,arm64-v8a,x86`, reported kernel `aarch64`, native bridge `libnb.so`.
This is the selected emulator/native-bridge scope. No new physical-device,
real-surface/reset or GPU workload observation is inferred from these tests.

No implementation extension hooks are registered. The requirements checklist
remains read-only, 16/16. No commit, source-content migration, accepted ADR rewrite,
capacity increase or Phase 9 task is part of this request.
