# Feature 013 closure

Completed 2026-11-06 under accepted
[ADR-0026](../../Docs/Architecture/Decisions/0026-level-centric-management.md).
All T001-T110 are implemented and verified. Final
[traceability](evidence/traceability.md) reconciles all 24 functional requirements,
six outcomes, 23 scenarios and 18 oracles with current executed evidence.
The read-only requirements checklist remains 16/16; no checklist markers or
accepted ADR history were changed to obtain completion.

## Delivered behavior

Both Sandbox and ContentValidation author/select a standalone Level. EngineRuntime
creates its World and persistent population, including valid empty roots, without
a required authored World or extra Common Level. Level-v2 main-only viewpoint and
bounded initial additive settings apply atomically. Strict startup/schema/package
errors report their actual failure without fallback or runtime source importing.

Both `PlayGame` and `PlayObject` use the same ordinary public
`GetLevelManager()`/`PlayLevelManager` surface for open, additive load, preload,
unload, lookup/status and request observation. Exact callback epoch, outer issuer,
thread, session/World/Level/object lifetime and candidate/cleanup ceilings remain
enforced. Managers are non-owning invocation borrows, reacquired each callback;
tokens are inert session-qualified values with bounded history.

Opening replaces the complete old World and additive/prepared populations.
Same-main reopening and opening an additive asset as main create fresh identities.
Preflight failure preserves the old publication. After certified old close, failed
activation leaves safe worldless recovery through the game manager; uncertified
cleanup retains owners and blocks progress until explicit certified drain.
Streaming accepts included undeclared AssetIds, coalesces one instance per asset,
reuses only drained associations and preserves survivor identity/time/viewpoint.

Data-only preload retains configuration/resources without population or hooks;
activation consumes retained configuration, minimum Loaded cannot downgrade Active,
and discard retains charges until acknowledgement. Hide/show changes extraction
while members keep updating with their individual flags/lifecycle. Lower
byte/claim/packet/fence obligations survive logical removal until actual users finish.

## World and session lifetime

Ordinary Level travel preserves explicitly session-owned PlayGame state while
replacing World/Level/object populations. Surface recreation preserves gameplay
and pending preparation identities while recreating graphics presentation resources.
Actual session reset creates a fresh PlayGame/World/player and invalidates old
manager/token authority even though the application arena remains alive.

Four final same-process lifecycle captures each observed two preparation reloads,
one playing reload, sessions 1 and 2 and checked shutdown for both sessions. Old
World `12:12`/player `1:1:12` became fresh World `13:1`/player `2:1:1`; the old
manager returned Cancelled and token NotFound. These are native host actions through
opt-in diagnostics, assessed separately from production mixed-cycle captures.

## Migration and compatibility

Both production projects use schema-3 Level-root selection and schema-2 manifests
with five selected Level roots, 27 technical assets and zero cooked World definitions.
Package membership includes manual targets independently of current residency.
Equal-cook closure, exact wire vectors, failed-publication preservation and both
project-owned codec checkers/APK families pass.

Migration is explicit: structural dry-run, isolated staged cook and real-codec
receipt precede guarded apply. Plans/receipts/journals bind identities, inputs,
preimages and outputs; stale/ambiguous/conflicting inputs reject without partial
authored writes. Resume/rollback stop on user edits. Shared Common/leaf identities
and source World files are preserved; committed journals are not replayed or
silently rolled back. The [actual source migration record](evidence/migration.md)
remains historical authority; fresh final fixtures and quickstart independently
execute both guarded workflows in isolated trees.

Legacy/PlayObjects eager profiles, explicit old World-root mode and exact Level-v1
meanings remain supported with explicit recook/version behavior. Opening a Level
never reinterprets a World AssetId. No identity-layout change, UObject,
reflection/code generation/GC, global current World or Core manager was introduced.

## Final verification and bindings

| Gate | Actual final result |
|---|---|
| Windows | 18/18 selections; 800/800 Debug/Automation and 778/778 Release cases each |
| Android/MuMu | 12/12 arm64 selections; 727/727 cases each, actual APK inspections and header/include contracts |
| Platform fixtures | 18/18 checks in each inventory; host authoring/wire/closure/migration/boundary observations |
| Real production | Four applications, each 120 mixed cycles, 12 Worlds, >=2 main/2 additive assets and 81 historical tuples |
| Rendering safety | Two held packets, actual incomplete native fences, multiframe uploads and exact final-main retained sets |
| Preload/presentation | Zero population while Loaded, safe discard/retained activation, 60 hidden/60 shown updates and 3/5 native draws |
| Real lifecycle | Four separate captures; preparation/play reload, fresh session, expired access and two checked shutdowns each |
| Measurements | 20 timing rows and 108 counter rows with exact high-water versus sampled semantics |
| Quickstart | Two starter/empty/cook/check/migration workflows; combined 200/200, GameFramework 118/118, successful public-contract host; 83 original files preserved |
| Reconciliation | Report/live-or-archived artifact/build/toolchain/include/input/APK/log/checker/codec/guide hashes verified; 134 named cases matched current logs |

Detailed receipts: [Windows](evidence/native-windows.md),
[Android](evidence/native-android.md), [production](evidence/production.md),
[lifecycle](evidence/lifecycle.md), [measurements](evidence/performance-memory.md),
[quickstart](evidence/quickstart.md), [named cases](evidence/native-cases.md).

- Revision: `ad78f6e2ac331baee91cb1cd273bd9c11c504b53` plus the implemented checkout.
- Native BuildFingerprint: `CFCE4E96AEF5D407FB71E1AE7F92862336D4FE35AD66440D447D7EC435C85146`.
- Unchanged resource profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
- Module/validation catalog SHA-256: `9DF4C3D9FFDB2147077D5C7C2F40B26A05170E0E4A1F0449F500D39E4118DBB7` / `8FC7E81C86D3C883F9456421346C68C44A630EA4424AF22649C5A63CCAAE445C`.
- Final index: `Saved/V013/p9/final-index.json`, SHA-256 `30AC2DB9A2EBBF543ABD2E24D4AABC6022EFA2675A445AA8F586521968D8CACA`.

The index uses explicit selected inventories. Archived bytes bind original report
hashes when later builds relink shared outputs. Earlier interrupted/source-guard/
hash-drift/quickstart attempts remain historical and are explained in traceability.
Markdown status updates do not alter the frozen build-input fingerprint. Raw
generated receipts stay under ignored Saved/Intermediate roots.

## Bounds, limits and deferred scope

All existing aggregate caps remain: 16 admitted populations/intents including
persistent, <=4 required initial populations/retained preparation owners, one
64-record session history, a unique 4 MiB source reservation, 2048 objects/pending,
4096 commands, 128 types, 4 MiB Framework metadata, 8 MiB native object requests,
64 KiB/object, 32 Asset scopes/64 nodes/1024 demands, 64 files/visual tuples and two
shader recipes, with unchanged CPU/GPU/retiring/IO/upload/packet limits. Historical
tuples/assets exceed current live capacities through certified reuse, without
raising capacities to pass validation.

Android observation is selected MuMu `127.0.0.1:16768`, ADB server 5061,
ASUS_AI2201_A/API 35, reported ABIs `x86_64,arm64-v8a,x86`, kernel `aarch64`,
native bridge `libnb.so`. Physical hardware and OS TERM/INIT are outside the agreed
scope. Measurements describe observed requests and logical/category counters;
sampled maxima can miss transient peaks. No total-process heap, FPS/hitch, thermal
or seamless activation guarantee follows from them.

Automatic spatial streaming, editor UI, seamless/network travel, cross-World
object transfer, repeated transformed instances, nested streaming, save games and
runtime source hot reload remain deferred as specified. No required Feature 013
Windows/MuMu gate remains open.
