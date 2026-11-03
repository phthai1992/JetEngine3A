# Feature011 implementation and verification record

Updated 2026-11-03. **Implementation and the declared verification scopes are complete.**
Tasks T001–T111 are complete. No commit or push was performed.

## Implemented result

GameFramework supplies PlayObject's five automatic hooks, checked PlayWorld
creation/inspection/typed visitor/removal, PlayGame, explicit type registration,
invocation-scoped input, transforms/visuals/viewpoints and bounded application
validation storage. It uses the sole Engine World and native ObjectId. No GC,
reference counting, reflection, second simulation World or Engine→Framework edge
was added. Generic native admission, readiness, checked cleanup and qualified
read-only visual feedback seats support the private Framework session adapter.

Both projects have independent managed games, input/time behavior and ordinary
managers. Legacy remains the default. PlayObjects has isolated compositions,
outputs, caches, staging and Android IDs. Checked source factories have no Legacy
fallback. The authoring guide's additional type compiles without shared-dispatch
changes. Accepted ADR-0024 and earlier decision bodies remain historical authority.

## Passed evidence

| Gate | Actual result |
|---|---|
| Windows native, both profiles | Debug549 / Release527 / Automation549 cases per profile; public/negative headers and compiler dependency extraction passed |
| Android native, both profiles and projects | Debug522 / Release522 cases in each selection on MuMu12, API35, ARM64 via `libnb.so` |
| Framework native | 82 cases in every matrix selection |
| Fixtures | Windows11 / Android14 checks per profile |
| Scale | 1000 objects ×10000 steps; 4,998,249 exact updates; prepare/start/stop/release1399 each; native destructors1400 |
| Movement | One second at30/60/120 steps:3.99999809 units final X in each run, tolerance0.001; paused/zero/disabled updates suppressed |
| Lifetime | 100 World changes including same-level reload,20 source-preserving resets,20 headless surface cycles; retained old views expire |
| Requested memory | Metadata1,143,640 bytes; separate application arena5,720 bytes; default object cap2048; native cap8MiB rejects before the next constructor; whole-process samples separately labeled |
| Legacy real applications | Windows/Android entry, content, input/drop/focus, surface and startup cleanup probes passed; original marker/count semantics preserved |
| Managed Windows | Both projects Debug/Release passed20 surface cycles and real application scenarios; physical-pixel captures inspected |
| Managed Android | Both projects Debug passed20 qualified native surface cycles, input/drop, replacement/reset and native fence/upload probes. Both Release apps passed launch/OS-command/capture runs; debug counters are explicitly unavailable |
| Terminal guards | Current Windows5 and Android5 subprocess cases returned expected86/0 |

The [executed evidence map](executed-evidence.md) maps all55 scenarios to
implemented oracles. The validation contract retains the36-FR/9-SC mapping.
Native execution is not substituted for missing live visual acceptance.

## Evidence roots

- Windows final matrix: `Saved/Validation/011-final-windows/570bdf6bc2a94e6685d9f70da2a573a5/`.
- Android final matrix: `Saved/Validation/011-final-android/6e3a326eac3e47c0b213a5cf710dbd3e/`.
- Legacy production: `Saved/Validation/011-legacy-production/a5ed1947eb0c4b3fadd0accba3a6e676/` plus its linked raw probe reports.
- Final managed runs and visual review: `Saved/Validation/011-final-managed/6deead0bf0a340b0ac2c5201203abbba/`.
- Complete milestone: `Saved/Validation/011-milestone/bundle.json`; immutable final attempt `27f87cdd8e4f48bca80e8282a88862e6/`. Earlier Inconclusive bundles remain historical.

Revision: `0e8b4366e1db0f24b8c7eede126541e1deaadf56`.
Build-input fingerprint: `CF2B417B6B88A6F9D2A87AEA6A2552E40A3DCECD38A1C205379F7BAD29E5CD93`.
Full authored dirty snapshots, profiles, source/header/factory/generated selection,
compiler/toolchain, executable/APK and cooked hashes are retained per receipt.
Native/build/test inputs still match the current source; prose reconciliation is
separate from compiled-input identity. Failed attempts were preserved.

## Device recovery and final observations

The initial Android Release attempt was preserved as Failed when MuMu instance12
(`Android Device-12`, `127.0.0.1:16768`, ADB5061) stopped responding. The user
restarted that exact instance and requested continuation. No other instance was
substituted. The resumed ContentValidation Debug20-cycle run, both Release
launch/OS-command/capture runs and current Android terminal guards passed.

All12 required representative captures were inspected and hash-bound separately
from functional logs. Sandbox shows the16×12 grid and both larger depth witnesses
with nearer-grid occlusion; ContentValidation shows eight full16-item rows plus
the four-item partial row and the independent indexed textured material. Native
submission counts are separate from visual inspection and hidden-fragment count.

Release deliberately omits debug callback/input/content/surface counters. Its20
OS action commands are recorded, but are not presented as20 observed native
window replacements on MuMu's per-app virtual displays. An additional Release
Home-control experiment did not observe the expected term-window event and is
retained as Failed historical data, not promoted. The20 actual qualified native
surface stress evidence comes from both managed Debug projects and the native
headless oracle in every required build configuration; Windows live resize
cycles and the separate Legacy Android OS recreation probe provide their own
platform evidence. This observability boundary is part of the final scope.

The complete immutable bundle separates native matrices, fixtures, Legacy
regression, functional applications, visual review, resource/cycle counters,
terminal guards and restricted authoring. The generic assessor passes that
bundle. Earlier Inconclusive bundles and their rejection remain preserved.

## Scope and fixtures

Windows captures use an explicit per-monitor-DPI-aware V2 caller fixture. Release
Windows uses an ignored hashed GPU database fixture adding the observed
RTX5060Ti (`10de:2d04`) with the existing low preset. The pinned Foundation and
product preset rules are unchanged. Original clipped/failed captures remain
historical and were not promoted.

Release omits debug counters. Its live reports distinguish launch/OS commands/
capture from Debug's callback, input-effect and visual-state witnesses. Android
Debug surface stress requests Foundation's actual render-target unload/load and
verifies new qualified native surface stamps; it does not claim MuMu OS Home/
Settings suspension when those activities occupy different virtual displays.
The separate Legacy probe exercised actual same-process OS surface recreation.
Android final force-stop is not evidence of root teardown; native checked-close
and observed replacement/reset supply their respective ownership proofs.

Physical ARM64 hardware is not claimed. Movement supplies no collision, gravity
or skeletal animation. Views remain native application-root borrows; use after
complete root destruction is unsupported. No missing capture or incomplete
milestone was promoted to Passed.
