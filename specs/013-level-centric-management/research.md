# Research: Level-centric Management

- Date: 2026-11-05; planning only, no builds/tests or source migration.
- Baseline: commit `ad78f6e`, Feature 012 complete in Windows/MuMu scope.
- Method: two read-only research agents examined access/sequencing and content/
  cooking/migration respectively; primary engine documentation checked separately.
- All design choices below are resolved proposals, not accepted implementation authority.

## R1 - Centralized interface versus centralized ownership

**Decision**: One GameFramework `PlayLevelManager` facade, identical getter on
PlayGame/PlayObject, explicit OpenLevel/LoadStreamLevel/PreloadStreamLevel/
UnloadStreamLevel plus lookup/status. It forwards to existing owners.

**Rationale**: One discoverable surface does not require mixing session sequencing,
simulation, IO and rendering ownership. Public boundaries remain graphics-free.
**Alternatives**: Split Game/World entry points preserve internals but miss the UX
request; Unity-style mode/default overload hides destructive intent; a general
GameplayStatics becomes an unrelated utility bucket; a global manager/TLS breaks
session isolation and explicit lifetime.

**Source**: `Framework/Source/GameFramework/Public/PlayGame.h:15-22`,
`PlayWorld.h:23-31`, `PlayObject.h:12-14`; runtime layer rules L4/L5/L6 and ADR-0024.

## R2 - Exact manager lifetime and permission ceiling

**Decision**: Application-arena borrow, session-qualified but invocation-bound;
exact anchor epoch, optional World/Level/object origin and candidate ceiling.
Reacquire each callback; tokens/snapshots may be retained. Safe worldless OnFrame
permits opening/status; cleanup issues no usable manager.

**Rationale**: A copied manager cannot become a session-wide back door for a closed
object or bypass activation restrictions through a retained PlayGame reference.
**Alternatives**: A cacheable manager following current World is convenient but
silently rebinds authority. A cacheable split-capability manager adds complexity
without helping the requested one-getter workflow.

**Source**: `Private/PlayApplication.h:19-53`, `PlayApplication.cpp:54-142`,
`PlaySessionAdapter.cpp:181-197`, `PlayDispatcher.cpp:61-68`. Existing RequestLevel
checks do not enforce exact epochs; that must be added, not assumed.

## R3 - Direct-Level open and same-asset restart

**Decision**: Prepare a bounded in-memory opening descriptor; target Level becomes
native persistent slot zero in a fresh World. Reuse existing preflight/checked-close/
publication. Coalesce identical pending opens, but restart an already active target.

**Rationale**: Removes World authoring without inventing a second simulation or
retaining a wrapper per Level. **Alternatives**: Rename OpenWorld loses root-kind
and same-target semantics; generated cooked World wrappers consume catalog entries
and keep static declaration coupling; promoting an additive population violates
complete replacement and stale-reference expectations.

**Source**: `EngineRuntime/Private/EngineRuntime.cpp:567-621` currently returns
AlreadyAtTarget for current authored World; `WorldContext.cpp:37-165` already owns
fresh World construction and checked old close. Explicitly change, do not alias.

## R4 - Dynamic bounded admission and session request history

**Decision**: Reuse 16 technical slots with an AssetId-to-slot mapping, generation/
admission-order qualification, persistent slot zero and fair advancement. Separate
the existing 64-record session history from World-slot reset; no multiplied ledger.

**Rationale**: Packaged assets can stream without declarations; old tokens remain
meaningful until bounded eviction. Teardown follows reverse admission order, not
recycled array index. **Alternatives**: Permanent catalog-to-slot assignments impose
a historical quota; an unbounded map is unnecessary for 16 live records; status
history is not ownership and must not retain or prematurely release plans.

**Source**: `EngineRuntime/Private/LevelTransitionQueue.{h,cpp}` static declaration
count/history reset; `SceneFramework/Private/LevelContentSession.cpp:54-79` checks
predeclared asset/slot; `PlaySessionAdapter` caches activeDeclarations and close ranks.

## R5 - Explicit Level-root formats and package closure

**Decision**: `.jetlevel` semantic v2 adds optional 0..3 initialStreamingLevels and
local viewpoint; schema-1 populations remain readable. Project schema 3 selects
`[Levels]`/GameDefaultLevel and AdditionalLevelRoots. Definition manifest schema 2
uses StartupLevel/LevelRoots. No semantic reuse of World-named ID fields.

**Rationale**: Saves per-main-screen settings without required World assets, while
preserving old version/field meanings. **Alternatives**: Put all startup in project
code (cannot migrate saved composition faithfully); silently accept new v1 fields
(breaks exact schema); guess root mode from whichever INI key exists (ambiguous).

**Source**: host `StartupConfigParser.cpp:21`, `SourceDocumentParser.cpp:22-39`,
`WorldLevelCooker.cpp:68-83`; SceneFramework `CookedLevelDocument.cpp:17-39` and
`LevelDocument.h:12-15`; generated boot currently requires StartupWorld.

## R6 - Lower-owned dependency policy and residency are different

**Decision**: Keep JETCOOK2 kind 5/envelope 2/DVAL encoding 1; hash actual semantic
version. Generic Asset definition edges allow Level -> technical/Level, while
SceneFramework enforces exact versioned DEPS. Opening references participate in
package closure, not automatic resident demands or recursive runtime activation.

**Rationale**: Current `AssetSessionService.cpp:16-22` rejects all kind5 -> kind5
edges; decoder changes alone would produce content that runtime refuses. Generic
kind validation is L3; startup meaning remains L6. **Alternatives**: Flattening
closure into DEPS breaks the existing key contract; interpreting main-screen data
in Asset creates an upward semantic dependency; retaining all opening references
for additive/preload needlessly spends bounds and changes behavior.

## R7 - Non-lossy migration

**Decision**: Explicit dry-run/apply migration creates distinct main entry Levels
per old World, records new identity mappings and preserves leaf assets/source
Worlds. Nonrepresentable cross-Level viewpoints and conflicting inputs reject.

**Rationale**: Sandbox and ContentValidation Default/Alternate share their Common
asset but choose different initial rooms. A simple root-path substitution loses
that distinction. **Alternatives**: Retype World AssetIds as Level IDs (corrupts
identity semantics); mutate Common in place (changes every referencing screen);
delete old files immediately (destroys independent legacy verification).

**Source**: each project's `Content/Worlds/{Default,Alternate}.jetworld`, schema-2
Project.psd1; real codecs in each LevelStreamingApplication.cpp; project managers
currently resolve persistent/room_a/room_b by string keys.

## R8 - Verification and external reference scope

**Decision**: Preserve existing lifecycle/pin/fence/resource bounds, prove two
project-owned Level-root workflows before new shared extraction, then run complete
same-source Windows and Android/MuMu matrices. New evidence is not borrowed from 012.

**Rationale**: Existing native group machinery is proven; direct roots, dynamic
slots and manager permissions are not. API usability is tested with one ordinary
header/entry point from both gameplay contexts. No physical-device requirement,
new threading policy, hitch guarantee or seamless/network travel is inferred.

**Primary references, consulted 2026-11-05**:

- [Unreal travelling](https://dev.epicgames.com/documentation/en-us/unreal-engine/travelling-in-multiplayer-in-unreal-engine):
  ordinary travel replaces the destination World; seamless travel is distinct.
- [Unity SceneManager](https://docs.unity3d.com/6000.0/Documentation/ScriptReference/SceneManagement.SceneManager.html):
  centralized discoverability for load/unload/lookup/status-style operations.
- [Unity LoadSceneMode](https://docs.unity3d.com/6000.0/Documentation/ScriptReference/SceneManagement.LoadSceneMode.html):
  Single closes scenes, Additive adds scenes; JetEngine borrows the UX distinction,
  not Unity's internal lifetime/global state or an assertion that Unity owns a UWorld.

No UObject/reflection/GC/codegen or engine machinery is copied. Governing
Constitution 4.0.0 and accepted ADR-0025 remain unchanged pending ADR-0026 approval.
