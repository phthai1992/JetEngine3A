# Feature 015 — US3 Evidence (T044–T054)

Scope: Scoped CPU/GPU coalescing, generation-qualified retention-reason bitsets (`AssetRetentionReason`, `GpuRetentionReason`, `GameContentRetentionReason`, `PlayContentRetentionReason`), cross-Level shared resource survivability, unused slot default catalog-only non-residency in Level v4, fixed-watermark packet/native drain (`DrainContent`) without advancing empty frames, certified shutdown retry (`FinalizeShutdown` / `SceneRenderer::Shutdown`), and checked `PlayLevelManager::ContentRetention` facade. Final 12-model / 100-cycle production workloads and MuMu ARM64 execution remain `Deferred` to US6 (`T094`–`T096`).

## Retained Failed Attempts & Iterative Controls (T054)

All earlier failed validation attempts are retained untouched under `Saved/Validation/015/us3/` per `T054` / Constitution rules:
- `Saved/Validation/015/us3/t044-red`: TDD red-phase compilation failure prior to `T047`–`T053` APIs (`AssetRetentionObservation`, `ContentPinRecord`, `GpuRetentionObservation`, `GameContentRetentionObservation`).
- `Saved/Validation/015/us3/t054-focused-win`, `t054-focused-win2`: intermediate test-fixture field alignment iterations.
- `Saved/Validation/015/us3/t054-focused-win3`: real bug caught in `GpuContentStore::Trim()` (`Collect()` now runs prior to retiring `Ledger::Unused` entries so claims belonging to newly closed scopes retire on trim) plus `LevelResidencyTests` claim-drop order and `LevelContentSessionTests` `PackLevelV4` `DEPS` chunk count offset (`132` vs `156`) + builtin component registration.
- `Saved/Validation/015/us3/t054-focused-win4`: caught remaining `Trim()` retire ordering and test bug fixed in `t054-focused-win5`.

## Two-Level Workload, Baseline Recovery & Certified Shutdown Oracles

- **Asset coalescing & cancel/ack (`AssetFormatTests`)**:
  - `US3 Preload without objects, deferred corrupt material rejection before upload, and post-eviction reload share exact charges`: verified two open scopes (`preloadScope`, `ownerScope`), corrupt material digest rejected (`DataInvalid`, null payload) before delivery even while `ownerScope` remains active, exact `baselineBytes` restoration after release+trim, and post-eviction legitimate reload from `laterScope`.
  - `US3 Asset retention observation tracks preload demand, held cancellation, reusable cache, and wrong-thread guard`: verified off-thread `ThreadViolation` leaves output unchanged, simultaneous `LevelDemand | Cancellation` reasons while a new demand joins a cancelling IO request, `ReusableCache` after all scopes close prior to `TrimCache()`, and monotonic non-wrapping `generation` after cache trim & reload (`allocatedBytes == metadataBytes`).
- **Cross-Level GPU resource accounting & delayed-fence drain (`RenderCoreTests`)**:
  - `US3 ContentPinLedger Describe exposes ledger mask, exact entry generations, submission obligation, and rejects invalid/off-thread`: verified `ContentPinRecord` exposes bitmask, exact per-entry generations, and `submissionObligation`, keeping retiring entries protected through delayed fence completion.
  - `US3 Cross-Level selections share geometry/materials, enforce 64 claim/pin pressure, and report delayed-fence retention`: verified shared geometry (`meshes == 1`) across two scopes, `HeldPacket` & `ScopeClaim` -> `IncompleteFence` (`submittedWatermark == 21`, `completedWatermark == 20`) -> fence-satisfied `Trim()` -> `ReusableCache` -> 64-pin saturation (`65th` rejects `CapacityExceeded`) -> final trim (`tuples == 0`, vertex buffer destroyed once).
- **Fixed-watermark drain, surface reload, device reset & certified shutdown (`RuntimeTests`)**:
  - `US3 Bounded retention observation separates zero claims from held packets/fences and validates off-thread guard`: verified with `ResidencyTestDevice` (`completionLag = 1`, `resourceProbe = true`) that destroying entities & releasing claims leaves `claims == 0` while `heldPackets > 0` explains live allocations without running empty advancing frames; `DrainContent(watermark, false)` releases held packets (`heldPackets == 0`) while accurately refusing to declare zero obligations while `IncompleteFence` remains; `DrainContent(watermark, true)` settles to `tuples == 0`, `claims == 0`, `heldPackets == 0`, `completedWatermark >= watermark` with unchanged submitted frame count.
  - `US3 FinalizeShutdown refuses destroying services while fence remains incomplete and succeeds on certified retry`: verified `FinalizeShutdown()` holds `SessionState::ShuttingDown` (`tuples > 0`) cleanly when `WaitIdle` fails / fence incomplete, then completes cleanly (`SessionState::Terminated`) on retry.
- **Level v4 effective demand separation & two-Level survivor (`SceneFrameworkTests`)**:
  - `US3 Level v4 data-only preload skips unused mesh defaults and keeps shared survivor resident across peer close`: constructed two Level v4 plans (`RoomA`, `RoomB`) referencing `MeshSections/mesh_valid.jec` (`mat_c.jec` override, `mat_unused.jec` as unused slot default in catalog only). Verified `constructedPlans` remained unchanged (`0` owners/components constructed), `mat_unused` stayed absent from `AssetRetentionObservation` (`0` demands/bytes), and closing peer `RoomA` (`ReleaseLevel` + `CloseScope(scopeA)` + `TrimCache()`) kept `RoomB`, `mesh_valid`, and `mat_c` resident under `LevelDemand`.
- **Facade boundaries (`GameFrameworkTests`)**:
  - `PlayLevelManager::ContentRetention` preserves existing `ContentStatistics` restrictions (rejects default/expired/Stop/Release/off-thread without mutating caller outputs; exercised in `PlayLevelManagerAccessTests` and `GameFrameworkPublicContractCompile`).

## Verification Runs

### 1. Focused Windows Native Matrix (`T054`)
Command: `Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -SuiteIds AssetFormatTests,RenderCoreTests,RendererTests,SceneFrameworkTests,GameFrameworkTests,RuntimeTests,GameFrameworkPublicContract,PublicContract -OutputDirectory Saved/Validation/015/us3/t054-focused-win5`
Result: **`Passed`** (`DurationMilliseconds: 285310`, `CatalogHash: 44CE40478C6518384C9852D49A10A144E1448B8C86B1CD1FCE3307310F001E1B`, `CompilerIncludes: Passed`).

| Suite | Status | Passed / Total | Duration (ms) |
| --- | --- | --- | --- |
| `AssetFormatTests` | Passed | 34 / 34 | 56 |
| `RenderCoreTests` | Passed | 24 / 24 | 376 |
| `RendererTests` | Passed | 19 / 19 | 340 |
| `SceneFrameworkTests` | Passed | 29 / 29 | 1079 |
| `GameFrameworkTests` | Passed | 227 / 227 | 46319 |
| `RuntimeTests` | Passed | 155 / 155 | 2174 |
| `GameFrameworkPublicContract` | Passed | 0 / 0 (compile) | 288 |
| `PublicContract` | Passed | 0 / 0 (compile) | 299 |

### 2. Module Dependency Boundary Audit
Command: `Tests/Architecture/verify-module-dependencies.ps1 -RepositoryRoot .` (`Saved/Validation/015/us3/t054-deps.log`)
Result: **`Passed`** (`Modules: 18`, `Targets: 43`, `NativeSuites: 26`, `Files: 379`, `Includes: 1965`).

### 3. Android Clang Arm64 Build (`T054`)
Command: `Scripts/Build/Android/BuildJetEngineAndroid.ps1 -RepositoryRoot . -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming` (`Saved/Validation/015/us3/t054-android-build.log`)
Result: **`Android Debug APK build passed`** (`BUILD SUCCESSFUL in 36s`, `ApkBytes: 11632796`); compiled targets include `AssetFormatTests` (`2709712` bytes), `RenderCoreTests` (`2706064` bytes), `RendererTests` (`2992064` bytes), `SceneFrameworkTests` (`11651568` bytes), `GameFrameworkTests` (`21690912` bytes), and `JetEngineRuntimeTests` (`12079904` bytes, including `ContentRetentionTests.cpp`).
- Status of Android device execution: `Deferred` to US6 (`T094`/`T096`).
