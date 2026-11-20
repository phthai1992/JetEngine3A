# Feature 015 Aligned Layout and Memory Accounting

**Feature**: `015-mesh-model-composition`
**Initial Foundation Census**: `2026-11-14` (`T011`; Rev `416f5f0c528cae080477bb96db52ae1717026a3b`)
**US4 Model Composition Census**: `2026-11-18` (`T074`; Final Closure Census reserved for Phase 9 `T102`)

## 1. Initial Framework & Component Layout Census (`T011`, Baseline)

Measured prior to `US4` by `PlayComponentLimitsTests` inside [GameFrameworkTests](../../../Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp):

- **Windows MSVC x64** (`Saved/Validation/015/foundation/native-windows-levelstreaming-debug/Windows-Debug/GameFrameworkTests.log`): `218/218` passed
- **Android ARM64-v8a / MuMu** (`Saved/Validation/015/foundation/native-android-levelstreaming-debug/Android-Debug/GameFrameworkTests.log`): `218/218` passed

| Symbol | Windows MSVC x64 (B) | Android Clang ARM64 (B) | Ceiling / Budget | Headroom (Win / And) | Status |
| --- | ---: | ---: | --- | --- | --- |
| `ComponentRecord` | `160` | `160` | `<= 160 B` (`maxComponents = 8192`, `maxComponentsPerOwner = 64`) | `0 B` / `0 B` | Fit (exact) |
| `SceneMutationRecord` | `32` | `32` | `<= 64 B` | `32 B` / `32 B` | Fit |
| `StaticMeshComponent` | `3584` | `3568` | `<= 4096 B` (`PlayLimits` per-component target) | `512 B` / `528 B` | Fit |
| `PlaySessionAdapter` | `10768` | `10752` | Inside `PlayLimits::metadataBytes` (`4,194,304 B`) | Fits metadata budget | Fit |
| `AdapterRequestedBytes` | `2862608` (`2.73 MiB`) | `2862592` (`2.73 MiB`) | `<= 4,194,304 B` (`4 MiB` metadata) / `<= 8,388,608 B` (`8 MiB` native pool) | `1,331,696 B` / `1,331,712 B` vs `4 MiB` | Fit |
| `PlayMeshSectionsSettings` | `5252` | `5252` | Value input descriptor | Stack/temporary copy | Recorded |
| `PreparedModelRef` | `80` | `80` | Non-owning value handle | Stack/handle value | Recorded |
| `PlayModelDesc` | `64` | `64` | Bounded creation descriptor | Value descriptor | Recorded |

## 2. Runtime, Render, and Packet Pool Census (`T011`, Baseline)

Measured by `LevelPacketLifetimeTests` inside [EngineRuntimeTests](../../../Engine/Source/Runtime/EngineRuntime/Tests/LevelPacketLifetimeTests.cpp):

- **Windows MSVC x64**: `150/150` passed; **Android ARM64-v8a / MuMu**: `139/139` passed

| Symbol | Windows MSVC x64 (B) | Android Clang ARM64 (B) | Ceiling / Budget | Headroom | Status |
| --- | ---: | ---: | --- | --- | --- |
| `RenderSelectionId` | `16` | `16` | `u64 domain + u32 index + u32 generation` (`16 B`) | Exact fixed value | Fit |
| `RenderContent` | `48` | `48` | `AssetId mesh(16) + AssetId material(16) + RenderSelectionId(16)` | Zero raw pointers | Fit |
| `RenderItem` | `144` | `144` | Packet draw item value (`world + RenderContent + AssetScope`) | Inside unique `4 MiB` packet pool | Fit |
| `FramePacketPool` | `784` | `784` | Metadata wrapper around fixed packet pool storage | `<< 4 MiB` | Fit |
| `FramePacketPool::StorageBytes` | `784` | `784` | Single unique `4 MiB` plan/packet pool invariant preserved | `4,193,520 B` vs `4 MiB` | Fit |

## 3. Initial Invariant Controls (`T011`)

- Compile-time and runtime checks in [PlayComponentLimitsTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp) and [LevelPacketLifetimeTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/LevelPacketLifetimeTests.cpp) assert aligned `sizeof`, fixed `8192 / 64` component capacity limits, `4 MiB` metadata / `8 MiB` native / `4 MiB` packet pool budgets, and tiny-limit rejection behavior without inflating caps.

---

## 4. US4 Post-Model-Composition Layout & Pool Accounting (`T074`)

Measured after full `T061`–`T073` implementation on both compilers:
- **Windows MSVC x64**: `GameFrameworkTests` (`232/232` passed) & `SceneFrameworkTests` (`35/35` passed)
- **Android Clang ARM64-v8a (MuMu NDK r21e `android-30`)**: `GameFrameworkTests` (`232/232` passed) & `SceneFrameworkTests` (`35/35` passed)

### 4A. Framework, Owner, Component, Batch & World Accounting (`[015.Layout]`)

| Symbol / Metric | Windows MSVC x64 (B) | Android Clang ARM64 (B) | Ceiling / Budget | Headroom (Win / And) | Status |
| --- | ---: | ---: | --- | --- | --- |
| `ComponentRecord` | `160` | `160` | `<= 160 B` (`maxComponents = 8192`) | `0 B` / `0 B` | Fit (exact `static_assert`) |
| `SceneMutationRecord` | `32` | `32` | `<= 64 B` | `32 B` / `32 B` | Fit |
| `StaticMeshComponent` | `3616` | `3616` | `<= 4096 B` ADR-0028 gate (`MaxObjectBytes = 65536`) | `480 B` / `480 B` | Fit |
| `PlayObject` | `208` | `208` | Native owner base (charges `8 MiB` native ceiling) | Per-instance | Fit |
| `SceneComponent` | `304` | `304` | Native spatial node/root (charges `8 MiB` native ceiling) | Per-node | Fit |
| `Record` (owner + batch fields) | `624` | `624` | `2048` fixed slots inside `4 MiB` metadata | `1,277,952 B` total array | Fit |
| `ComponentOwnerLinks` | `12` | `12` | `2048` fixed slots inside `4 MiB` metadata | `24,576 B` total array | Fit |
| `Command` | `8` | `8` | `4096` fixed slots (`WorkKind` owner + component batching) | `32,768 B` total array | Fit |
| `AccessKey` | `104` | `104` | Fixed inside `PlayAccessArena` | Inline value | Fit |
| `PlayAccessArena` | `7648` | `7648` | Fixed inside `PlayApplication` / `PlaySessionAdapter` | Inline member | Fit |
| `PlayComponentState` | `72` | `72` | Owns fixed `ComponentRecord`/`SceneMutationRecord`/`Order`/`OwnerLinks` | Inline member | Fit |
| `PlayWorldState` | `5864` | `5864` | Inline member of `PlaySessionAdapter` (holds `reservedModelComponents_`/`Bytes_`) | Inline member | Fit |
| `PlaySessionAdapter` | `10800` | `10784` | Included in `AdapterRequestedBytes` | Inside `4 MiB` | Fit |
| `AdapterRequestedBytes` (`default 8192/2048`) | `2960944` (`2.82 MiB`) | `2960928` (`2.82 MiB`) | `<= 4,194,304 B` (`4 MiB` `PlayLimits::metadataBytes`) | `1,233,360 B` / `1,233,376 B` | Fit |
| `PlayApplication` | `7744` | `7744` | Reserved with `AdapterRequestedBytes` inside `4 MiB` metadata | Leaves `1,225,616 B` / `1,225,632 B` for provider | Fit |
| `LevelContentSession` (Provider) | `100600` | `100568` | Must fit `1,225,616 B` / `1,225,632 B` provider metadata headroom | `1,125,016 B` / `1,125,064 B` remaining! | Fit |
| `PlayMeshSectionsSettings` | `5256` | `5256` | Stack/batch transfer struct (32 slots + material UUIDs) | Copied into component | Recorded |
| `PlayModelNodeOverride` | `146` | `146` | Stack caller slice (`<= 64` nodes/batch) | Copied in `ReserveBatch` | Recorded |
| `CompositionRequirements` | `24` | `24` | Batch reservation transfer struct | Value | Recorded |
| `PreparedModelInfo` | `160` | `160` | Model query metadata struct | Value | Recorded |
| `PreparedModelRef` | `80` | `80` | Non-owning semantic handle | Value | Recorded |
| `PlayModelDesc` | `64` | `64` | Model creation descriptor | Value | Recorded |
| Native Object Pool Cap | `8388608` (`8 MiB`) | `8388608` (`8 MiB`) | `PlayLimits::nativeObjectBytes` (`MaxObjectBytes = 65536`) | Separate from `4 MiB` metadata | Enforced |

### 4B. SceneFramework Retained Store, Decode Scratch, Destructor, World & Packet Accounting (`[015.SF.Layout]`)

| Symbol / Metric | Windows MSVC x64 (B) | Android Clang ARM64 (B) | Ceiling / Budget / Role | Status |
| --- | ---: | ---: | --- | --- |
| `PlanPool` | `24` | `24` | Handle over application-borrowed `4 MiB` (`4,194,304 B`) storage | Fit |
| `PlanDecodeContext` | `16` | `16` | Transient/retained pool slice + destructor list (`DestructorEntry` cleanup) | Fit |
| `PreparedModelStore` (fixed header/slots) | `23016` | `23016` | `64` `LayoutEntry` + `64` `ModelEntry` + `16` `BatchEntry` (`LevelContentSession` member) | Fit (`< 512 KiB`) |
| `StoredMeshLayout` (in `4 MiB PlanPool`) | `2656` | `2656` | Retained copied mesh layout per unique mesh | Inside `4 MiB PlanPool` |
| `StoredModelNode` (in `4 MiB PlanPool`) | `144` | `144` | Immutable normalized node config (`<= 63` nodes/model) | Inside `4 MiB PlanPool` |
| `ModelSlotOverride` (in `4 MiB PlanPool`) | `81` | `81` | Immutable node baseline override (`<= 32` slots/node) | Inside `4 MiB PlanPool` |
| `ModelDocument` / `ModelNodeDesc` | `264` / `192` | `264` / `192` | Decode descriptor value types (`ModelDecodedStorage = 176,672 B`) | Fit (`< 256 KiB`) |
| `PreparedLevel` | `7528` | `7528` | Up to `4` transient opening/preload plans (`7,528 * 4 = 30,112 B`) | Disposed after finish |
| `LevelDocument` / `WorldDocument` | `5408` / `1488` | `5408` / `1488` | Source plan headers | Fit |
| `World::World` | `504` | `440` | Runtime world service | Fit |
| `World::SettlementWork` (handle) | `8` | `8` | Unique `4 MiB` (`4,194,304 B`) transform capture ceiling (`World.cpp:36`) | Fit |
| `RenderItem` / `RenderScene` / `RenderContent` | `144` / `176` / `48` | `144` / `176` / `48` | Render snapshot / draw item packet structs (`FramePacketPool` ceiling `4 MiB`) | Fit |
| `GpuContentStore` / `AssetSessionService` / `EngineRuntime` | `8` / `8` / `8` | `8` / `8` / `8` | Pimpl service handles (`Asset` `Storage` <= `4 MiB` metadata / payload limits) | Fit |

### 4C. Measured Unique 4 MiB PlanPool Peak & Transient Plan Disposal (`[015.SF.StorePeak]`, `[015.SF.TransientDispose]`)

- **Worst-Case Saturation (`64` unique layouts + `64` unique `63`-node models in one `4 MiB PlanPool`)** in [PreparedModelLimitsTests.cpp](../../../Framework/Source/SceneFramework/Tests/PreparedModelLimitsTests.cpp):
  - **Windows MSVC x64**: Peak used = `173,056 B` (`4.13%` of `4 MiB`); Final retained (`64` full `63`-node models + layouts after transient decode scratch rewind) = `49,432 B`.
  - **Android Clang ARM64**: Peak used = `173,056 B` (`4.13%` of `4 MiB`); Final retained = `49,440 B`.
  - `65th` layout and `65th` model reject cleanly with `CapacityExceeded` while leaving `UsedBytes()` unchanged (`tinyPool.UsedBytes()` exact rollback proved at both failure and `ClearAll() == 0`).
- **Real-Fixture `LevelContentSession` Transient Plan Disposal**:
  - Opening `TransientTest` + `MiniHouse` peaks `PlanPool` at `3,520 B` (Win) / `3,536 B` (And), then `FinishOpening(..., true)` disposes transient `PreparedLevel` scratch (`3,520 -> 3,240 B` Win; `3,536 -> 3,248 B` And) while retaining immutable `PreparedModelStore` entries for subsequent `FindPreparedModel` / `ReservePreparedModelBatch` / `ComposePreparedModelNode` / `FinishPreparedModelBatch` batching, restoring `planCurrent == 0` cleanly upon `CloseChecked()`.

### 4D. Exact-Limit, One-Over & Unsafe-Close Reservations (`PlayComponentLimitsTests.cpp` `T074`)

Verified live via `HeadlessHost` on both **Windows MSVC x64** (`232/232`) and **Android Clang ARM64** (`232/232`):
1. **Metadata ceiling (`4 MiB`)**: Requesting `remainingMeta + 1` bytes rejects in `IGameInstanceSource::Create` with `CapacityExceeded` and `factoryCalls == 0` (before invoking `IPlayLevelContentFactory::CreateSession`).
2. **Per-owner component ceiling (`maxComponentsPerOwner`)**:
   - Exact `3` (`PlayObject` root + `2` model nodes): succeeds (`createdComponents == 3`, `reserves == 1`, `finishes == 1`, `cancels == 0`, `aliveAfterShutdown == 0`).
   - One-over (`maxComponentsPerOwner = 2`): rejects with `CapacityExceeded` prior to owner/component construction and cancels the batch lease (`reserves == 1`, `finishes == 0`, `cancels == 1`, `aliveAfterShutdown == 0`).
3. **Native byte ceiling (`nativeObjectBytes`)**:
   - Exact (`sizeof(PlayObject) + 3 * sizeof(SceneComponent)` = `1120 B`): succeeds (`reserves == 1`, `finishes == 1`, `cancels == 0`).
   - One-under (`exactBytes - 1` = `1119 B`): rejects with `CapacityExceeded` prior to construction and cancels the batch (`reserves == 1`, `finishes == 0`, `cancels == 1`, `aliveAfterShutdown == 0`).
4. **Unsafe close during `Pending` batch reservation**:
   - Calling `Host::Shutdown()` immediately after `CreateModel` returns `Pending` (`OnFrame`) cleanly drives `Detach` -> `CancelRecordModelBatch`, executing `CancelPreparedModelBatch` (`finishes == 0`, `cancels == 1`) with `0` surviving native objects or leaked reservations.

---

## 5. US6 Final Inventory & Pre-Closure Layout Verification (`T093`, `T094`, `T102`)

Re-verified after all Phase 8 code edits (probe separation into `EngineRuntime`, `ModelsEntry` authored behavior fix, Windows/Android capture & evidence tooling updates) at commit `ef77bde646ac2fb4f6c538b5ea741c185c63ac97`:

- **Windows MSVC x64 (`Saved/Validation/015/us6/t093-win-ls-debug`)**:
  - `GameFrameworkTests` (`232/232` passed), `SceneFrameworkTests` (`38/38` passed), `CombinedTests` (`227/227` passed), `RuntimeTests` (`155/155` passed).
- **Android Clang ARM64 (`Saved/Validation/015/us6/t093-and-ls-debug`)**:
  - `GameFrameworkTests` (`232/232` passed), `SceneFrameworkTests` (`38/38` passed), `CombinedTests` (`216/216` passed), `RuntimeTests` (`144/144` passed).

| Metric | Windows MSVC x64 (B) | Android Clang ARM64 (B) | Budget / Ceiling | Result |
| --- | ---: | ---: | --- | --- |
| `ComponentRecord` / `StaticMeshComponent` | `160` / `3616` | `160` / `3616` | `<= 160 B` / `<= 4096 B` | Fit |
| `PlaySessionAdapter` / `AdapterRequestedBytes` | `10800` / `2960944` | `10784` / `2960928` | `<= 4,194,304 B` (`4 MiB` metadata) | Fit |
| `LevelContentSession` / `PreparedModelStore` | `100600` / `23016` | `100568` / `23016` | Remaining metadata `> 1.12 MiB` | Fit |
| `PlanPool` `64`-model saturation peak / retained | `173056` / `49432` | `173056` / `49440` | Unique `4,194,304 B` (`4 MiB`) `PlanPool` | Fit |
| Fixture `planBeforeFinish -> planAfterFinishRetainedStore` | `3520 -> 3240` | `3536 -> 3248` | Disposes transient `PreparedLevel` scratch | Fit |
| `RenderSelectionId` / `RenderContent` / `RenderItem` | `16` / `48` / `144` | `16` / `48` / `144` | Fixed value structs inside `4 MiB` packet pool | Fit |
| `FramePacketPool` / `StorageBytes` | `784` / `784` | `784` / `784` | Single unique `4 MiB` packet pool | Fit |
| Production `Sandbox` / `ContentValidation` steady `planCurrent` | `9256` (`planPeak = 103016` / `103048`) | `9264` (`planPeak = 103040` / `103072`) | `4,194,304 B` (`4 MiB`); `frameworkMetadata = 3138504` Win / `3138496` And | Verified (`t095-win-prod-v4`, `t096-mumu-sb-v4`, `t096-mumu-cv-v2`) |
