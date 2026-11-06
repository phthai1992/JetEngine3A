# US2 manager interface/access checkpoint

T041-T052 are implemented and verified. This is the interface/access/routing checkpoint over existing lower
seats. Full six-activity cross-story acceptance still requires US3/US4/US5 and
T108/T109. Production project content/configuration has not been migrated.

## Implemented behavior

`PlayLevelManager.h` exposes all twelve members through identical const/noexcept
GetLevelManager getters on PlayGame and PlayObject. Values contain non-owning
arena keys, exact callback epoch, outer/getter object identities, candidate Level
qualification and a permission ceiling. Copies allocate no arena slot, retain no
native owner and do not enlarge the request/plan pools or terminal reserves.

Scoped Invocation/CallbackIssuer guards record and restore the outer callback
issuer on the application arena. Both getters inherit it through nested visitors;
game-getter use after the invoking object ends is Cancelled. Capturing a game
getter during construction/binding cannot regain permission after the nested
stage returns. Default, wrong-thread, expired epoch/session/World/object, forbidden
stage/ceiling and target/catalog checks precede operational provider/queue access.

Safe worldless frames support open, startup/request observations and statistics.
World operations reject while worldless. Candidate lookup/visibility targets only
its own qualified group; global trim rejects. Content intents reuse existing
native staging and become eligible after publication, or cancel on rollback.
Request observations share the existing session history and copied status mapping.
Loaded data has no Level view; rejection leaves output values unchanged.

Commands currently map AssetIds to the production provider's opening descriptor
seats. Included unadmitted assets report Unloaded and can unload as AlreadyAtTarget
without consuming a slot. Loading/preloading an undeclared target remains
Unsupported until US4; no AssetId is cast to a slot or a World identity. Old-mode
OpenLevel reports Unsupported with explicit migration/recook guidance.

## Focused verification and test-first record

- Ordinary positive one-header/getter/member contracts and intended native-seat
  rejection compiled on both MSVC and Android NDK Clang in
  `Saved/V013/t044/contracts.log`. Expected-failure fixtures are separately listed
  in the validation catalog and never enter shipping/test source registrations.
- The buildable skeleton produced **102/110**, with eight manager behavior cases
  failing before routing implementation (`t044/red-final.log`, `red-result.json`).
  Earlier compile/debug attempts are preserved and are not acceptance results.
- Focused implemented GameFramework suite passes **111/111**, including both
  issuer bases, output/error/receipt mapping, worldless recovery, old-mode rejection,
  exact epochs/thread/origin, self-removal via retained game/nested visitors,
  constructor ceiling and cleanup/session-reset denial.
- Candidate tests exercise open/load/preload/unload in Setup/Prepare/Start/Ready,
  with both commit and rollback: **32 permutations inside one registered case**.
  Own/peer lookup/visibility and denied trim are independently tested from both
  getters in all four activation stages. These are explicit lower-seat fixtures,
  not production semantic/preload/resource acceptance.
- The ordinary public authoring program compiles every manager member from both
  base types and executes fresh getters in actual game/object callbacks. Its
  Windows runtime exits 0; final both-compiler receipts follow below.
- Native initialization/shutdown suite passes **130/130**. Host authoring suite
  passes **15/15**, including rejecting old starter metadata before source writes.

## Configure-failure audit and fix

The initial red audit exposed an access violation when OnConfigure threw in a
deferred content application. `t044/configure-debugger.log` records the null-owner
call in EngineRuntime::FinishWorldAttempt from BeginShutdown after completed
initialization rollback had released the game. This was a real failure, not an
expected passing negative or a compile-contract result.

BeginShutdown now finishes deferred preparation only while its game owner exists.
Certified init rollback with no admitted opening can finalize safely; live retained
preparation still drains normally. The isolated `manager-configure-failure` probe
now exits 0 and is also an ordinary regression. Native tests independently cover
failed-return and throwing OnInit followed by repeated final shutdown. No owner,
World, callback or preparation is fabricated to mask the failure.

## Boundary controls

Paired fixtures reject namespace/static/thread-local manager storage, native and
parser includes and Private-root grants. The positive fixture permits local
invocation-bound values and harmless scalar static constants. Shared source-only
rules run in both Foundation and module-dependency checkers; ordinary compiler
contracts separately prove the include roots and absence of native manager seats.

## Final platform receipts

All seven native selections and both platform fixture inventories passed through
`Tests/Validation/run-validation.ps1`, serialized Windows first, then the selected
MuMu/project selections, then platform fixtures. These are the final source-bound
Phase 3-4 startup/interface observations, not final whole-feature acceptance.

| Platform / selection | Configuration | Aggregate cases / checks | Result |
|---|---|---:|---|
| Windows combined graph, both real project suites | Debug | 740/740 | Passed |
| Windows combined graph, both real project suites | Release | 718/718 | Passed |
| Windows combined graph, both real project suites | Automation | 740/740 | Passed |
| Android Sandbox / MuMu | Debug | 674/674 | Passed |
| Android Sandbox / MuMu | Release | 674/674 | Passed |
| Android ContentValidation / MuMu | Debug | 674/674 | Passed |
| Android ContentValidation / MuMu | Release | 674/674 | Passed |
| Windows fixtures | Registered platform inventory | 16/16 checks | Passed |
| Android fixtures | Registered platform inventory | 17/17 checks | Passed |

Counts aggregate registered suites and overlap lower/combined coverage. They are
not unique case counts or line/branch coverage percentages. Ordinary/public-header
contracts and actual compiler include evidence passed on both graphs. All four
Android rows also inspected their actual production APK. Both real factories/codecs
exercise isolated Level-root/default-edit/empty/invalid startup; shipping content
remains the old World-root package until the later explicit migration tasks.
Android Level-root ZIP assessor fixtures separately prove complete stored closure
and rejection of a missing additional root; they are not migrated shipping APKs.

Final identities:

- BuildFingerprint: `BCB6C580F17527AD33DF5D2CED4F9941D4653ED9C6224DDAF254FD486495A454`.
- Module catalog SHA-256: `DDE51EE94653F9DE0A6748AE830265004E785AA2A81730944D0ACD0F3082FAFE`.
- Validation catalog SHA-256: `1212441FEADF7117E0B1E85C48389B73A5DC2A44ABF28746E388389D4C2D2DE1`.
- Unchanged resource profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
- [Receipt index](../../../Saved/V013/phase34-index.json), SHA-256
  `8502A70C6ECA129AB665FEC4614E743B30CE6069D2EA71BF5A68963EA836D2F9`.

The index binds all nine report hashes, source/profile/catalog identities, actual
compiler includes, public compile contracts, device and APK provenance. Final
reconciliation verified current native artifacts, include artifacts and fixture
script hashes against the reports, and unchanged code BuildFingerprint. Authored
document/task reconciliation changes the dirty fingerprint without changing that
native build fingerprint. Earlier failed/aborted attempts remain historical.

MuMu: serial `127.0.0.1:16768`, ADB server 5061, model ASUS_AI2201_A, API35,
ABI list `x86_64,arm64-v8a,x86`, reported kernel `aarch64`, native bridge `libnb.so`.
This is emulator/native-bridge execution. The full 30-selection shipping-profile
matrix, production GPU/resource/lifecycle workloads, guarded migration and final
six-activity cross-story reconciliation remain T053 onward/T103-T109.

No before/after implementation extension hooks are registered in this checkout.
