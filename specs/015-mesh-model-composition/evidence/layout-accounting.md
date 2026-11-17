# Feature 015 Initial Aligned Layout and Memory Accounting

**Feature**: `015-mesh-model-composition`
**Recorded**: `2026-11-14`
**Stage**: Initial Foundation Census (`T011`; Final Closure Census reserved for Phase 9 `T102`)
**Source Revision / DirtyFingerprint**: `416f5f0c528cae080477bb96db52ae1717026a3b` / `BD0454FAE52182E6FF8D48BEAF8CF8EB3A58B2F383A4B5C4120BAD1B0D050363`

## 1. Framework & Component Layout Census (`[015.Layout]`)

Measured by executing `PlayComponentLimitsTests` inside [GameFrameworkTests](../../../Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp) under both `LevelStreaming / Sandbox / Debug` native runs:

- **Windows MSVC x64** (`Saved/Validation/015/foundation/native-windows-levelstreaming-debug/Windows-Debug/GameFrameworkTests.log`): `218/218` passed
- **Android ARM64-v8a / MuMu** (`Saved/Validation/015/foundation/native-android-levelstreaming-debug/Android-Debug/GameFrameworkTests.log`): `218/218` passed

| Symbol | Windows MSVC x64 (B) | Android Clang ARM64 (B) | Ceiling / Budget | Headroom (Win / And) | Status |
| --- | ---: | ---: | --- | --- | --- |
| `ComponentRecord` | `160` | `160` | `<= 160 B` (`maxComponents = 8192`, `maxComponentsPerOwner = 64`) | `0 B` / `0 B` | Fit (exact) |
| `SceneMutationRecord` | `32` | `32` | `<= 64 B` | `32 B` / `32 B` | Fit |
| `StaticMeshComponent` | `3584` | `3568` | `<= 4096 B` (`PlayLimits` per-component target) | `512 B` / `528 B` | Fit |
| `PlaySessionAdapter` | `10768` | `10752` | Inside `PlayLimits::metadataBytes` (`4,194,304 B`) | Fits metadata budget | Fit |
| `AdapterRequestedBytes` | `2862608` (`2.73 MiB`) | `2862592` (`2.73 MiB`) | `<= 4,194,304 B` (`4 MiB` metadata) / `<= 8,388,608 B` (`8 MiB` native pool) | `1,331,696 B` / `1,331,712 B` vs `4 MiB` | Fit |
| `PlayMeshSectionsSettings` | `5252` | `5252` | Value input descriptor (32 copied slots + keys + material UUIDs) | Stack/temporary copy before native charge | Recorded |
| `PreparedModelRef` | `80` | `80` | Non-owning value handle (domain/level/slot/gen/modelIndex/modelGen/modelId/contentKey) | Stack/handle value | Recorded |
| `PlayModelDesc` | `64` | `64` | Bounded creation descriptor (`<= 64` node overrides span + transform) | Value descriptor | Recorded |

## 2. Runtime, Render, and Packet Pool Census (`[015.RuntimeLayout]`)

Measured by executing `LevelPacketLifetimeTests` inside [EngineRuntimeTests](../../../Engine/Source/Runtime/EngineRuntime/Tests/LevelPacketLifetimeTests.cpp):

- **Windows MSVC x64** (`RuntimeTests.log`): `150/150` passed
- **Android ARM64-v8a / MuMu** (`RuntimeTests.log`): `139/139` passed (`CombinedTests`: `207/207` on Android, `218/218` on Windows)

| Symbol | Windows MSVC x64 (B) | Android Clang ARM64 (B) | Ceiling / Budget | Headroom | Status |
| --- | ---: | ---: | --- | --- | --- |
| `RenderSelectionId` | `16` | `16` | `u64 domain + u32 index + u32 generation` (`16 B`) | Exact fixed value | Fit |
| `RenderContent` | `48` | `48` | `AssetId mesh(16) + AssetId material(16) + RenderSelectionId(16)` | Zero raw pointers | Fit |
| `RenderItem` | `144` | `144` | Packet draw item value (unchanged inline array/matrix shape + `RenderContent`) | Inside unique `4 MiB` plan/packet pool | Fit |
| `FramePacketPool` | `784` | `784` | Metadata wrapper around fixed packet pool storage | `<< 4 MiB` | Fit |
| `FramePacketPool::StorageBytes` | `784` | `784` | Single unique `4 MiB` plan/packet pool invariant preserved | `4,193,520 B` vs `4 MiB` | Fit |

## 3. Invariant & Tiny-Limit Controls Verified

- Compile-time and runtime checks in [PlayComponentLimitsTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp) and [LevelPacketLifetimeTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/LevelPacketLifetimeTests.cpp) assert aligned `sizeof`, fixed `8192 / 64` component capacity limits, `4 MiB` metadata / `8 MiB` native / `4 MiB` packet pool budgets, and tiny-limit rejection behavior without inflating caps.
- No per-component dynamic heap allocation, no `RenderSelectionId` raw pointer, and no `PreparedModel` heap plan pointer was added.
- Phase 9 `T102` will record final post-implementation sizes alongside these initial values.
