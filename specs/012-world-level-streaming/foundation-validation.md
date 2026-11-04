# Feature012 Phase 2 foundation validation

Completed 2026-11-04 (Asia/Bangkok), T007–T026 only. ADR-0025 all-owner acceptance remains the authority; no new Foundation role or Constitution amendment. Concrete project proof preceded every shared foundation change: [T007/T008/T009](prototypes.md).

- Revision: `29b373bd8dff6feb1b5175763a37b2692ab2c5fb`.
- Native build-input fingerprint: `53A1B30AFC53B92B8180F662F73CC166C9C833218B5E2B8026C3762CD4717BD9` (unchanged across all selected final receipts).
- Catalog SHA-256: `0C89A2D42EAD70AFE1AB72751C3312AB632B2832B29D1D607EF0048E7B996654`.
- Resource profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C` (unchanged).
- Complete authored dirty fingerprints differ as Markdown ownership/review records were reconciled during runs; source/build identity excludes that prose and was checked after every selection.

| Platform | Profile | Project | Configuration | Result | Receipt |
|---|---|---|---|---|---|
| Windows | Legacy | Sandbox | Debug | 583/583 Passed | [Report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Windows-Legacy-Sandbox/Windows-Debug/report.json) |
| Windows | Legacy | Sandbox | Release | 561/561 Passed | [Report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Windows-Legacy-Sandbox/Windows-Release/report.json) |
| Windows | Legacy | Sandbox | Automation | 583/583 Passed | [Report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Windows-Legacy-Sandbox/Windows-Automation/report.json) |
| Windows | PlayObjects | Sandbox | Debug | 583/583 Passed | [Report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Windows-PlayObjects-Sandbox/Windows-Debug/report.json) |
| Windows | PlayObjects | Sandbox | Release | 561/561 Passed | [Report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Windows-PlayObjects-Sandbox/Windows-Release/report.json) |
| Windows | PlayObjects | Sandbox | Automation | 583/583 Passed | [Report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Windows-PlayObjects-Sandbox/Windows-Automation/report.json) |
| Android | Legacy | Sandbox | Debug | 542/542 Passed | [Report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Android-Legacy-Sandbox-Debug-Retry/Android-Debug/report.json) |
| Android | Legacy | Sandbox | Release | 542/542 Passed | [Report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Android-Legacy-Sandbox/Android-Release/report.json) |
| Android | Legacy | ContentValidation | Debug | 542/542 Passed | [Report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Android-Legacy-ContentValidation/Android-Debug/report.json) |
| Android | Legacy | ContentValidation | Release | 542/542 Passed | [Report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Android-Legacy-ContentValidation/Android-Release/report.json) |
| Android | PlayObjects | Sandbox | Debug | 542/542 Passed | [Report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Android-PlayObjects-Sandbox/Android-Debug/report.json) |
| Android | PlayObjects | Sandbox | Release | 542/542 Passed | [Report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Android-PlayObjects-Sandbox/Android-Release/report.json) |
| Android | PlayObjects | ContentValidation | Debug | 542/542 Passed | [Report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Android-PlayObjects-ContentValidation/Android-Debug/report.json) |
| Android | PlayObjects | ContentValidation | Release | 542/542 Passed | [Report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Android-PlayObjects-ContentValidation/Android-Release/report.json) |

Windows solutions build both production projects, and native suites include both real project paths/prototypes; the selected project receipt is Sandbox. Android was explicitly rebuilt/executed/inspected for each project/profile/configuration. All public-header, negative authority/metadata and actual compiler-include checks passed. Android APK inspection passed for all eight selections.

| Architecture/validation inventory | Result |
|---|---|
| Windows | 11/11 Passed; [report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Fixtures/Windows-Debug/report.json) |
| Android | 14/14 Passed; [report](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/Fixtures/Android-Debug/report.json) |

## Implemented foundation scope

- T007–T009: two independent project TOML-to-scalar cookers and real-game native saved-population/load/unload/reload proof, with distinct content/protocols. Existing Legacy game factories are composed through public callbacks, not replaced with test-double gameplay. Named native cases ran on Windows and MuMu before shared extraction.
- T010/T013/T014: owner-only 16-slot native Level groups, root compatibility, full World-qualified identities, generation retirement, candidate publication/extraction flags, entity membership, selective deferred native release and cross-Level parenting rejection. EntityId stays 12 bytes and ObjectId stays 16; World is not made an Object.
- T011/T015/T016: immutable bounded counted file/shader views with the legacy three-file adapter, counted typed loading, generic JETCOOK2 header/chunk/DEPS/canonical UTF-8 scalar validation and worker-captured dependency metadata. Legacy technical JETCOOK1 bytes/readers remain compatible; gameplay body schemas/codecs are still higher-layer work.
- T017/T018: default-compatible native boot/preparation/operation/status/resource seats, and public Host content factory/session seam. Providers are fresh, uniquely owned, checked on failed/null/throwing outputs and retained on uncertified close. Source storage is single-leased until provider close certifies safety.
- T019/T020: parent-qualified Level arena slots, inherited invocation epochs, candidate/cleanup ceilings, terminal close reserves and generation expiry; root PlayLevel/Create/GetLevel/member refs and new ending causes. No view allocation, RC, TLS or global current-Level provider is introduced.
- T012/T021–T023: explicit service-owned bounded claim/recording/submission tokens and fence/generation tests; unique residency owner and move-only pins through renderer/packets. Coarse shared_ptr store surfaces and their test callers are removed. The staged root path has four bounded compatibility stores with one aggregate 64-cache-tuple quota, while existing GraphicsRHI recording/upload/fence ownership protects physical resources.
- T024: source-owned 4 MiB plan/config/boot pool is deducted from the existing 160/60 MiB remainder, leaving Asset 156/56 MiB minus adapter metadata. Legacy declares zero. Failed reservations preserve limits; no profile cap increases.
- T025/T026: new tests and native owner/public authoring guards registered in the authored shared catalog consumed by both overlays; complete same-source native/header/Legacy/PlayObjects/MuMu matrices and architecture fixtures executed. Shipping targets do not reference prototype/test targets.

## Remaining feature work

This completes common foundations, not the streaming stories. Deferred startup remains explicitly Unsupported until its sequencer increment rather than falsely running the eager path. Actual document schema/codecs, shared SceneFramework/WorldLevelTool extraction, slot request queues, atomic managed activation/selective hooks, fine-grained per-Level technical de-duplication/eviction and preload/visibility remain T027 onward. The existing compatible root residency path still retains its private CPU-scope behavior until US5 migration; no final per-Level reclamation acceptance is inferred here.

The terminal epoch model reserves admitted object cleanup at the World parent and per-Level close notifications before normal admission. No render thread, new job policy, fixed-step simulation, ECS, reflection or GC is added.

## MuMu provenance and failure disposition

User-selected MuMu instance 12 / Android 15 API35 / serial `127.0.0.1:16768` was used through test ADB port5061. Reports identify emulator kind, ABI/native bridge and actual executable/APK hashes. These are emulator native/header/package results; physical ARM64, real shared GPU fence, graphical surface and thermal evidence remain separate later obligations.

- Initial expected-RED compiler oracles preceded the new API surfaces; those compilation failures are not runtime acceptance passes.
- The first Windows integration build found one remaining shared_ptr packet test caller, which was migrated to the explicit pool/token seat before the complete passing rebuilds.
- An Android device attempt lost its ADB connection; an orphaned daemon held the captured output pipe. The testing server was moved to a persistent foreground tool session and MuMu was reconnected; missing-report runs remain failed, never promoted.
- The new native Level-owner negative fixture initially lacked its approved math include capability and failed for the wrong reason. Its compiler context was corrected; final MSVC/Clang logs show actual private-access rejection.
- A generated-output fixture was mistakenly run concurrently with the first final Android Debug build and recreated shared Build/Android CMake input. That Debug build failed while Release passed. After fixture completion, Debug was rebuilt/executed in a fresh retry directory, then all remaining native selections were serialized. The original failed report is retained and excluded from the final successful selection set.

## Reproduction and immutable evidence

Run the existing validation entry with `-Scope Native`, each platform/profile/project and `-Configuration All`. For MuMu add `-DeviceKind MuMu -DeviceSerial 127.0.0.1:16768 -AdbServerPort 5061`; keep the testing ADB server alive before launching capture. Native validation builds both project host cookers, produces bounded binaries and copies them into ignored cooked fixtures before native execution. Run Fixtures separately from native build matrices because generated-output controls mutate shared generated roots.

- [Summary with selected receipt hashes](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/foundation-summary.json).
- [Serialized matrix driver](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/run-matrix.ps1) and [serialized Android retry/remainder driver](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/resume-android.ps1).
- [source before](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/source-before.json) / [source after](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/source-after.json).
- [MuMu selection](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/mumu-selection.json) / [ADB selection](../../Saved/Validation/012-phase2-final/32b7aae4db864313aac0209b1ff2825a/device-selection.txt).

Generated logs/builds/cooks remain ignored. Checklist markers remain read-only (16/16); pre/post implementation hook registration is absent.
