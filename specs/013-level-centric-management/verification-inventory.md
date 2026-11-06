# Feature013 verification inventory - T006

Recorded after T004/T005: 18 Windows and 12 selected-MuMu native/header/include/
package baseline selections passed. [Baseline](baseline.md) binds actual source,
module/validation catalogs and unchanged resource profiles. This inventory neither
registers absent sources nor treats baseline cases as Feature013 acceptance.

## Existing authored registrations

Authority: `Scripts/Build/JetEngineModules.psd1` and
`Tests/Validation/JetEngineValidation.psd1`, schema 1. Before Feature013 source
changes, resolved graphs contain 39 Windows targets/22 native suites and 33 Android
targets/17 native suites. Source counts below are common authored entries; platform
overlays/transitive library references remain as resolved by the shared graph.

| Target | Owner | Platforms | Common sources / role |
|---|---|---|---|
| JetEngineRuntimeTests | EngineRuntime | Windows/Android | 21, no Framework linkage |
| JetEngineTests | EngineRuntime | Windows/Android | 35, combined concrete project integration |
| GameFrameworkTests | GameFramework | Windows/Android | 15, managed/provider/lifetime contracts |
| GameFrameworkPublicContractCompile | GameFramework | Windows/Android | 3, CompileContract with restricted ordinary roots |
| SceneFrameworkTests | SceneFramework | Windows/Android | 3, codecs/charged plans/provider |
| WorldLevelToolTests | WorldLevelTool | Windows host only | 7, HostTool/pinned private parser capability |
| SandboxLevelPrototypeTests | Sandbox | Windows/Android | 3, prior Feature012 proof, not a new Level-entry proof |
| ContentValidationLevelPrototypeTests | ContentValidation | Windows/Android | 3, independent prior proof |

Existing startup/additive/preload/recovery/request/budget/packet tests are explicitly
listed in native catalogs. Project startup/additive/preload suites enter CombinedTests;
EngineRuntime-only suites use lower-owned callbacks, never Framework includes.
Host codec checkers already exist independently for both projects. Source/header
ownership and validation-suite IDs must continue to agree on both compiler graphs.

## Oracle ownership and new work

| Oracle | Lowest owners / existing seat | Planned Feature013 addition |
|---|---|---|
| V01 | EngineRuntime startup; both project codecs/factories | T007 root contract, T010 driver, T013/T014 direct-entry proofs; later US1 startup |
| V02 | WorldLevelTool parser/source tests; project startup tests | Explicit tagged schemas/startup selection and failure fixtures, T021/T024 onward |
| V03 | GameFramework ordinary-header contract | Manager one-header/getters/member coverage, T041/T043/T050 |
| V04 | GameFramework access/lifecycle suites | Exact epoch/issuer/candidate matrix and boundary negatives, T042/T045-T051 |
| V05 | EngineRuntime travel; project lifecycle tests | Two proof fresh-versus-surviving identities, then full US3 fault/reopen acceptance |
| V06 | Native/managed startup/recovery/failure tests | Worldless and preflight/post-close fault cases, T024/T053-T064 |
| V07 | Native group/admission and project additive suites | Proof fixed noninitial slots first; full reusable AssetId admission is T065-T076 |
| V08 | GameFramework selective lifecycle; World groups | Survivor and reverse-admission cleanup/mapping cases, T066/T071-T075 |
| V09 | SceneFramework plans/decoders; native startup | Versioned main-only opening settings and aggregate reservations, T022/T026/T034/T055 |
| V10 | Native/managed/SceneFramework preload suites | Dynamic manager data-only preparation/activation, T093-T100 |
| V11 | GameFramework visibility; World extraction | Manager presentation/census, T094/T098-T100 |
| V12 | EngineRuntime LevelTransitionQueue/request tests | T008 64-record/pending/eviction/reset probes, T017 single session history; later staged arbitration |
| V13 | WorldLevelTool/SceneFramework/Asset wire tests | Exact v1/v2 source/DEPS/key vectors and independent wire oracle |
| V14 | WorldLevelTool authoring/integration | Validated migration/journal/conflict-safe recovery, T077-T083 |
| V15 | Asset envelopes/catalog, host closure and APK inspection | Level-to-Level package closure, exact unloaded roots, two-cook preservation |
| V16 | Native budget/packet, SceneFramework pool, production harnesses | T008 ownership-independent history; later actual unchanged-cap mixed workloads |
| V17 | Launcher/runtime and actual production harnesses | Source-bound surface/session/reset/shutdown observations, T079/T091/T105/T106 |
| V18 | Legacy/PlayObjects, architecture/public-header gates | T007 defaults/layout, T011 real factory/lease forwarding, then manager/parser/native/global negatives |

## Planned proof/test registration order

1. Stage `LevelRootContractTests.cpp` and `ContentOperationHistoryTests.cpp` under
   EngineRuntime Tests in T007/T008. Register only after T009 makes their interface
   buildable; keep the behavior-red reset probe isolated until T017.
2. T010 executes a project-independent operational callback fixture, not only
   Unsupported declarations. No Framework dependency enters native-only tests.
3. T011 stages `GameFramework/Tests/LevelRootProviderContractTests.cpp`; T012 registers
   it after it exists, and runs the factory/ContentSessionLease forwarding test
   before project behavior proofs.
4. T012 creates both projects' `Tools/LevelEntryPrototype.cpp` and
   `Source/<Project>/Private/<Project>LevelEntryPrototype.cpp` before adding separate
   non-shipping host/native targets and validation IDs. Real project registrations
   and independent providers follow in T013/T014; no absent file is registered now.
5. T015 prepares actual baseline kind-5 v1/technical fixtures without kind-4 wrappers;
   host/native receipts remain separate. T016 records both observed proofs before
   any new shared semantic extraction. Fixed proof slots are not full V07 acceptance.
6. T019 reconciles sources/suites/headers/preparation; T020 runs both compiler graphs,
   selected MuMu and old-mode regressions with new source/profile identities.

## Output isolation and read-only ignore coverage

Windows graph paths already isolate Legacy/PlayObjects/LevelStreaming in
`Build/Windows`, `Binaries/Win64`, `Intermediate/Win64` and generated composition
roots; Windows builds both projects. Android LevelStreaming additionally isolates
project work in `Intermediate/Android/LS/S` and `LS/C`; all matrices serialize.
Native APK output identities come from the selected graph, not guessed paths.

Raw evidence uses fresh short `Saved/V013/` roots; long per-selection names can push
temporary ContentValidation manifests to Windows' path limit (the failed baseline
attempt is retained). Proof fixtures use ignored DerivedData/Saved/Intermediate roots.
Read-only `git check-ignore` confirmed repository/project evidence/compiler outputs
are ignored; `.gitignore` already covers root/project Binaries/Intermediate/
DerivedData/Saved, compiler binaries, editor/temp/log/environment files. No broader
ignore, absent source registration, test-to-shipping edge or resource-cap change
was needed. No Docker/npm/ESLint/Prettier/Terraform/Helm setup applies.

## T019 registration reconciliation (2026-11-06)

Current graphs now contain 43/35 targets and 26/19 native suites (Windows/Android).
All sources exist and module/validation suite owners agree. Root/history tests are
registered only in EngineRuntime's native/combined suites; leased-provider tests
belong to GameFrameworkTests. Four project-owned host/native entry targets remain
separate and non-shipping, with explicit Android stable output mappings.

The boundary check correctly rejected TestSupport imports from the initial Private
proof/harness colocation. Provider code remains in project Private files; native
test drivers now live under their owning Tests roots, with project-private witness
headers. Engine/Tests/LevelEntryFixture.h is a generic test-only counted-catalog
loader, extracted only after both real proofs/T016, not shared gameplay or a shipping
provider. No boundary checker or production dependency was broadened.

The runner invokes prepare-level-entry-prototypes.ps1 after baseline fixture
generation, binding actual real-codec entry payloads and separate host receipts.
Windows Debug native/public-header/actual-include integration passed 708/708;
the final registered source set compiled on Android. Final all-selection receipts
remain T020. Checklists are unchanged; task completion is not requirements-checklist
mutation or full V01-V18/user-story acceptance.
