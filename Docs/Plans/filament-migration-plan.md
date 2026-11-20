# Kế hoạch Chuyển đổi Kiến trúc JetEngine: The Forge → Google Filament

Ngày lập: 2026-11-20. Phạm vi: toàn bộ tầng Foundation, Core Math, Platform (OS/Window/Input/IO), Render L3, Material Pipeline, Launcher và Governance.

**Trạng thái: Kế hoạch thực thi đề xuất (Proposed Migration Plan).** Tài liệu này ghi lại các quyết định thiết kế đã thống nhất và lộ trình 6 Milestone (16 Sub-milestone) để các session triển khai đọc trực tiếp. Tài liệu **không** thay thế Constitution hay ADR đã được chấp nhận; mọi bước code đều tuân thủ cổng phê duyệt **M1** trước khi triển khai.

---

## 1. Mục tiêu & Tổng quan kiến trúc

Chuyển đổi toàn bộ nền tảng đồ họa, tầng OS/IO và toán học của JetEngine từ **The Forge** sang **Google Filament** theo kiến trúc chuẩn **SOLID**, dễ mở rộng, dễ bảo trì, hiệu năng cao và **không viết lớp cầu nối chắp vá**.

Kết thúc quá trình chuyển đổi:
- **L0 Foundation**: Google Filament (pinned source tag, build-once có cache trong `DerivedData`, **Vulkan-only** trên Windows & Android) thay hoàn toàn The Forge.
- **L1 Core & Platform**:
  - `Engine/Source/Runtime/Core/Public/Math.h` tự sở hữu toán học thuần C++ (0 dependency ngoài, `Mat4` column-major 64-byte `alignas(16)` khớp `filament::math::mat4f`), chuẩn hóa hệ tọa độ **Right-Handed (`+X` phải, `+Y` lên, `-Z` hướng nhìn camera)**.
  - Kích hoạt module `Engine/Source/Runtime/Platform` thuần **Win32 + Android NDK** (`Window/Surface`, `App Loop`, `Native Input`, `Packaged Read-only IO`, `Logging`).
- **L3 Render Services**: Thay `GraphicsRHI` (low-level command list) + `ForgeBackend` bằng bộ contract mức **Scene/Resource** tách theo **ISP** (`RenderBackend`: `IRenderDevice`, `IRenderResourceService`, `ISceneSubmitter`, `IRenderDiagnostics`) cùng `FilamentBackend` (Adapter/Facade/Retained-Sync) và `NullRenderBackend` (headless tests). Giữ nguyên `RenderCore` (`RenderScene`, `GpuContentStore`, `ContentPin`, `ViewMatrices`) và `Renderer` (`SceneRenderer`).
- **L4 Launcher**: Thu gọn `Launcher` thành **Composition Root** đúng chuẩn SRP.
- **Phạm vi Parity-first (OCP-ready)**: Đạt 100% tương đương tính năng hiện tại (`UnlitColor.mat`, `UnlitTextured.mat`, `JETMESH2` sectioned meshes, per-slot material overrides, `.jetmodel`, `Sandbox` & `ContentValidation` across `Legacy`/`PlayObjects`/`LevelStreaming`, resource budgets, automation screenshots) và gỡ sạch The Forge trước khi mở feature PBR/Lights/IBL/glTF ở bước tiếp theo.

---

## 2. Kiến trúc mục tiêu (SOLID & Design Patterns)

```mermaid
flowchart TD
    L7["L7 Game: Sandbox / ContentValidation"] --> L6["L6 Gameplay: GameFramework / SceneFramework"]
    L6 --> L5["L5 World: Slot Entities / RH Transforms / RenderScene Extract"]
    L4R["L4 EngineRuntime (Session / Phases / WorldContext)"] --> L5
    L4L["L4 Launcher (Composition Root)"] --> L4R
    L4L --> PLAT["L1 Platform (Bridge: Win32 / Android NDK)"]
    L4L --> FB["L3 FilamentBackend (Adapter / Facade / Retained-Sync)"]

    L4R --> REN["L3 Renderer (SceneRenderer Orchestrator)"]
    REN --> RC["L3 RenderCore (RenderScene / GpuContentStore / ContentPin)"]
    REN --> RB["L3 RenderBackend (ISP: Device / Resource / Submitter / Diagnostics)"]
    RC --> RB
    RC --> ASSET["L3 Asset (CookedPayload / AssetSessionService)"]
    FB --> RB
    NULLB["TestSupport: NullRenderBackend / ResidencyTestBackend"] --> RB

    FB --> FIL["L0 Google Filament (Vulkan-only, Private-only)"]
    PLAT --> APP["L1 Application (Input / FrameTime / ReloadReason)"]
    L4R --> OBJ["L2 ObjectRuntime (Core-only)"]
    OBJ --> CORE["L1 Core (Pure C++ JetEngine::Math / RuntimeResult)"]
    ASSET --> CORE
    RB --> CORE
    APP --> CORE
```

| Nguyên lý / Pattern | Nơi áp dụng cụ thể |
| --- | --- |
| **SRP** | `Platform` quản lý OS/Window/IO/Input; `Core` quản lý Math/Diagnostics; `RenderCore` quản lý `RenderScene` & GPU residency; `Renderer` điều phối frame; `FilamentBackend` chỉ dịch sang Filament; `Launcher` chỉ nối dây (Composition Root). |
| **OCP** | `MaterialTemplate` (`.filamat`) + bảng `MaterialParamValue` và `RenderScene` sẵn sàng mở rộng sang `StandardPBR.mat`, Lights, IBL, Shadows mà không sửa contract cũ. |
| **LSP** | `FilamentBackend` và `NullRenderBackend` đảm bảo cùng bất biến (device epoch, handle generation, upload ticket, fence retirement, surface lifecycle). |
| **ISP** | Tách `IGraphicsDevice` cũ thành 4 interface hẹp: `IRenderDevice`, `IRenderResourceService`, `ISceneSubmitter`, `IRenderDiagnostics`. |
| **DIP** | `Core` có 0 external dependency; `RenderCore`/`Renderer`/`EngineRuntime` chỉ biết interface L3 thuần JetEngine; `#include <filament/...>` bị khóa tuyệt đối trong `FilamentBackend/Private/**`. |
| **Bridge** | `Platform/Public` tách khỏi `Platform/Private/Windows` (Win32) và `Platform/Private/Android` (NDK). |
| **Adapter + Facade** | `FilamentBackend/Private` ẩn toàn bộ `filament::Engine`, `SwapChain`, `Scene`, `View`, `Camera`, `RenderableManager`, `TransformManager`, `Fence`. |
| **Retained-Sync + Flyweight** | `FilamentSceneSync` ánh xạ `RenderItem::objectId -> utils::Entity` tái sử dụng qua các frame (chỉ gọi `TransformManager::setTransform` khi di chuyển); Mesh/Texture/Material chia sẻ qua `GpuContentStore`. |

---

## 3. Ràng buộc quan trọng & Điều kiện tiên quyết

1. **Governance (Constitution 4.0.0 → 5.0.0 & ADRs 0029–0032)**:
   - Theo [constitution.md](../../.specify/memory/constitution.md), mọi thay đổi cross-module và foundation boundary phải được phê duyệt Constitution Amendment + Superseding ADRs **trước khi sửa code**.
   - Bản sửa đổi **Constitution 5.0.0** phải giữ nguyên nguyên văn lịch sử phê duyệt 3.0.0 (2026-08-06) và 4.0.0 (2026-10-31); không chỉnh sửa ngữ nghĩa thân `## Context` của các ADR đã Accepted (`0002`, `0004`, `0005`, `0006`, `0009`, `0010`, `0015`, `0016`, `0019`, `0020`).
2. **Yêu cầu Toolchain cục bộ (trước M4)**:
   - CMake >= 3.22, Ninja, MSVC/`clang-cl` hỗ trợ C++17/20.
   - **Android NDK**: nâng từ `21.4.7075529` lên NDK tương thích Filament (khuyến nghị **NDK r26d** hoặc **r27**).
   - **Windows Vulkan**: driver GPU hỗ trợ Vulkan 1.1+ (và Vulkan SDK nếu bật validation layers ở Debug).
3. **Thay đổi Hệ tọa độ**:
   - Chuyển sang Right-Handed (`+X` phải, `+Y` lên, `-Z` hướng nhìn camera) ở M2.2; cập nhật nhất quán `ViewMatrices`, `ViewMatrixConventionTests`, và camera/fixture mặc định trong `Sandbox` và `ContentValidation`.

---

## 4. Lộ trình chia 5 Đợt Orchestration (6 Milestones — 16 Sub-milestones)

| Đợt | Milestones | Trọng tâm | Cổng xanh kết thúc đợt |
| --- | --- | --- | --- |
| **Đợt 1** | **M1** (M1.1–M1.3) | Constitution 5.0.0 Proposal + ADR-0029..0032 + đồng bộ Docs | Duyệt tường minh của chủ repo + `test_adr_status.py` & `verify-documentation.py` PASS |
| **Đợt 2** | **M2 + M3** (M2.1–M2.2, M3.1–M3.4) | `Core/Math` thuần C++ + Right-Handed + Module `Platform` (Win32 & Android NDK) | Gỡ `FoundationMath`; toàn bộ unit tests `Core`, `World`, `RenderCore`, `Platform`, `Framework` PASS |
| **Đợt 3** | **M4** (M4.1–M4.3) | Build cache Filament (`DerivedData`) + `matc` → `.filamat` + `AssetCooker` | Static libs Win64 Debug/Release + Android `arm64-v8a` + `matc.exe` + `AssetFormatTests` PASS |
| **Đợt 4** | **M5** (M5.1–M5.3) | `RenderBackend` (ISP) + refactor `RenderCore`/`Renderer`/`EngineRuntime` + `FilamentBackend` | 100% headless suites + `FilamentBackendTests` (`Backend::NOOP`) PASS |
| **Đợt 5** | **M6** (M6.1–M6.3) | `Launcher` Composition Root + gỡ sạch The Forge + Build Win/Android + Governance Lock + Nghiệm thu | Build xanh Win64 Vulkan + Android Vulkan APK; full validation matrix, screenshots, `p1-resource-profile` PASS |

---

### Milestone 1 (M1) — Governance, Constitution 5.0.0 & Superseding ADRs

#### M1.1 — Dự thảo & Phê duyệt Constitution 5.0.0
- **[NEW]** `.specify/memory/proposals/0002-filament-platform-core-math.md`: Đề xuất sửa đổi Constitution II & III (`4.0.0 -> 5.0.0`), ghi rõ Motivation, Compatibility impact, Migration plan (M1–M6), Verification/Removal và bảng Affected owner scopes.
- **[MODIFY]** `.specify/memory/constitution.md` *(chỉ thực hiện ở Bước 1B sau khi có phê duyệt tường minh)*:
  - Nâng `4.0.0 -> 5.0.0`, bảo toàn nguyên văn lịch sử 3.0.0 và 4.0.0.
  - **Principle II**: Khóa `#include` Filament chỉ trong `Engine/Source/Runtime/FilamentBackend/Private/**`; khóa Win32/Android NDK includes chỉ trong `Engine/Source/Runtime/Platform/Private/**`; cấm tuyệt đối mọi kiểu/header Filament, Vulkan, Win32, Android NDK trong `Public/`; ghi rõ giai đoạn chuyển tiếp rút bỏ hoàn toàn The Forge ở M6.
  - **Principle III**: Khôi phục `Core` độc lập 100% (chỉ C++ STL, bỏ ngoại lệ `FoundationMath`).

#### M1.2 — Bộ 4 Superseding ADRs (ADR-0029 → ADR-0032)
- **[NEW]** `Docs/Architecture/Decisions/0029-platform-runtime-module-and-composition-launcher.md` (partially supersedes `ADR-0004`, `ADR-0005`, `ADR-0019`, `ADR-0020`).
- **[NEW]** `Docs/Architecture/Decisions/0030-engine-owned-core-math-and-right-handed-convention.md` (supersedes `ADR-0006`, partially supersedes `ADR-0010`).
- **[NEW]** `Docs/Architecture/Decisions/0031-scene-resource-render-backend-and-filament.md` (partially supersedes `ADR-0002`, `ADR-0009`, `ADR-0015`).
- **[NEW]** `Docs/Architecture/Decisions/0032-filament-material-pipeline-and-derived-build-cache.md` (extends/partially supersedes `ADR-0016`, `ADR-0017`).

#### M1.3 — Đồng bộ Tài liệu Kiến trúc & Module READMEs *(Bước 1B sau phê duyệt)*
- **[MODIFY]** `Docs/Architecture/Decisions/README.md`, `Docs/Architecture/01-architecture-overview.md`, `Docs/Architecture/02-module-map.md`, `Docs/Architecture/03-dependency-rules.md`, `Docs/Architecture/09-runtime-layers.md`, `Engine/Source/Runtime/Platform/README.md`.
- **[NEW]** `Engine/Source/Runtime/RenderBackend/README.md`, `Engine/Source/Runtime/FilamentBackend/README.md`.

---

### Milestone 2 (M2) — `Core/Math` Thuần C++ & Hệ tọa độ Right-Handed

#### M2.1 — Triển khai `JetEngine::Math` Thuần C++ trong `Core`
- **[MODIFY]** `Engine/Source/Runtime/Core/Public/Math.h`:
  - Xóa `#include "Common_3/Utilities/Math/MathTypes.h"`.
  - Định nghĩa `Vec2`, `Vec3`, `Vec4` (`alignas(16)`), `Quaternion` (`alignas(16)`), `Mat3`, `Mat4` (`alignas(16)`, column-major 64-byte khớp `filament::math::mat4f`), `Transform` (khởi tạo mặc định an toàn, không rác bộ nhớ).
  - Kiểm chứng bằng `static_assert(sizeof(Mat4) == 64 && alignof(Mat4) == 16)`.
- **[MODIFY]** Dọn sạch ~383 call-site trong `World`, `RenderCore`, `Renderer`, `GameFramework`, `SceneFramework`, `Sandbox`, `ContentValidation` sang cú pháp API sạch của `JetEngine::Math`.
- **[MODIFY]** `Engine/Source/Runtime/World/Public/EntityTransform.h` & `PlacementReparent.cpp`: Giữ nguyên thứ tự `Translation * Rotation * Scale` và `parentWorld * childLocal`.
- **[DELETE]** `Engine/Source/Runtime/Core/Tests/ForgeMathConventionTests.cpp` → **[NEW]** `Engine/Source/Runtime/Core/Tests/CoreMathConventionTests.cpp`; cập nhật `MathPublicContractCompile.cpp`.
- **[MODIFY]** `Scripts/Build/JetEngineModules.psd1` & `Scripts/Build/ResolveJetEngineBuildGraph.ps1`: Gỡ capability `FoundationMath` và `UsesFoundationMath`.

#### M2.2 — Chuẩn hóa Hệ tọa độ Right-Handed
- **[MODIFY]** `Engine/Source/Runtime/RenderCore/Public/ViewMatrices.h` & `Private/ViewMatrices.cpp`:
  - Giữ bộ giải Gauss-Jordan `double` kiểm tra NV1 (`rcond > 2^-17`) trong `TryMakeViewFromWorld`.
  - Chuyển `TryMakePerspective` sang **Right-Handed, OpenGL clip-space `z ∈ [-1, 1]`** (`-near -> -1`, `-far -> +1`, khớp `filament::Camera::setCustomProjection`; Reverse-Z do Filament quản lý nội bộ).
- **[MODIFY]** `ViewMatrixConventionTests.cpp` và các fixture camera/transform trong `Sandbox` & `ContentValidation` sang quy ước nhìn `-Z`.

---

### Milestone 3 (M3) — Kích hoạt Module `Engine/Source/Runtime/Platform` (Tách tầng OS)

#### M3.1 — Public Contracts của `Platform` (`Engine/Source/Runtime/Platform/Public/`)
- **[NEW]** `PlatformWindowDesc.h`, `IPlatformWindow.h` (opaque `std::uintptr_t NativeWindowHandle()`, kích thước, focus/minimized).
- **[NEW]** `PlatformLifecyclePolicy.h` (chuyển từ `FoundationHostLifecyclePolicy.h`).
- **[NEW]** `IPlatformApplication.h` (`IPlatformAppHooks` & `IPlatformApplication`).
- **[NEW]** `PlatformPackagedBytes.h` (chuyển `CookedByteReadWorker` + factory `CreatePackagedByteSource`).
- **[NEW]** `PlatformLog.h` (thay `RAW_LOGF`).
- **[NEW]** `PlatformInput.h` (chuyển `NativeInputBuffer`, `InputSampleAssembler`, `OrderedInputAssembler`, `InputFocusTracker`).

#### M3.2 — Triển khai Windows Native (`Engine/Source/Runtime/Platform/Private/Windows/`)
- **[NEW]** `Win32Window.h/.cpp`, `Win32Application.h/.cpp` (`WNDCLASSEXW`, message pump, `WM_SIZE`/`WM_ACTIVATEAPP`/`WM_CLOSE`, `QueryPerformanceCounter`).
- **[NEW]** `Win32NativeInput.h/.cpp` (di chuyển trực tiếp nhánh Win32 RawInput + `SetWindowSubclass` từ `NativeInputAdapter.cpp`).
- **[NEW]** `Win32PackagedByteSource.cpp` (`CreateFileW`/`SetFilePointerEx`/`ReadFile` read-only dưới `Cooked/`, chặn path traversal).
- **[NEW]** `Win32Log.cpp` (`OutputDebugStringA` + `stderr`).

#### M3.3 — Triển khai Android Native (`Engine/Source/Runtime/Platform/Private/Android/`)
- **[NEW]** `AndroidApplication.h/.cpp` (`android_main` + NDK `android_native_app_glue` độc lập; xử lý `APP_CMD_INIT_WINDOW`, `APP_CMD_TERM_WINDOW`, `APP_CMD_WINDOW_RESIZED`, `APP_CMD_PAUSE`/`RESUME`, `APP_CMD_DESTROY`).
- **[NEW]** `AndroidNativeInput.h/.cpp` (di chuyển trực tiếp nhánh Android `AInputEvent` từ `NativeInputAdapter.cpp`).
- **[NEW]** `AndroidPackagedByteSource.cpp` (`AAssetManager_open`/`AAsset_read`/`AAsset_seek64`).
- **[NEW]** `AndroidLog.cpp` (`__android_log_print`).
- **[MODIFY]** `Scripts/Build/Android/Packaging/app/src/main/AndroidManifest.xml` & `build.gradle`: dùng `android.app.NativeActivity` với `libJetEngine.so` (bỏ `ForgeBaseActivity.java`).

#### M3.4 — Build Graph & Unit Tests của `Platform`
- **[MODIFY]** `Scripts/Build/JetEngineModules.psd1`: Đăng ký `Platform` và `PlatformTests`.
- **[NEW]** `Engine/Source/Runtime/Platform/Tests/`: Di chuyển & mở rộng `PlatformLifecyclePolicyTests.cpp`, `CookedByteReadWorkerTests.cpp`, `InputSampleAssemblerTests.cpp`, `NativeInputBufferTests.cpp`, `NativeInputAdapterTests.cpp`, `PackagedByteSourceTests.cpp`.

---

### Milestone 4 (M4) — Filament Build Cache (`DerivedData`) & Pipeline Material (`matc` → `.filamat`)

#### M4.1 — Pin Filament Source & Script Build-Once Cache
- **[NEW]** `Engine/Foundation/Revisions/filament.psd1`: Pin release tag ổn định + commit + `ExpectedNdkRevision` (r26d/r27) + cờ build Vulkan-only.
- **[NEW]** `Scripts/Build/BuildFilamentFoundation.ps1`:
  - Cache tại `DerivedData/Foundation/Filament/<CacheKey>/` (`include/`, `lib/`, `bin/matc.exe`).
  - Cờ CMake **Vulkan-only**: `-DFILAMENT_SUPPORTS_VULKAN=ON`, `-DFILAMENT_SUPPORTS_OPENGL=OFF`, `-DFILAMENT_SUPPORTS_METAL=OFF`, `-DFILAMENT_SUPPORTS_WEBGPU=OFF`, `-DFILAMENT_SKIP_SAMPLES=ON`, `-DFILAMENT_ENABLE_JAVA=OFF`.
  - Build Win64 `Debug` (`/MDd` + `.pdb`) + `Release` (`/MD`) + `matc.exe`, và Android `arm64-v8a` `Debug` + `Release`.
- **[MODIFY]** `Scripts/Build/Windows/VerifyFoundationPrerequisites.ps1` & `Scripts/Build/Android/VerifyAndroidPrerequisites.ps1`.

#### M4.2 — Material Sources (`.mat`) & `matc` Compilation
- **[NEW]** `Engine/Content/Materials/UnlitColor.mat` & `Engine/Content/Materials/UnlitTextured.mat`.
- **[NEW]** `Scripts/Build/CompileFilamentMaterials.ps1`: Gọi `matc.exe -p desktop -a vulkan -O` (Windows) và `-p mobile -a vulkan -O` (Android) xuất ra `Intermediate/<Platform>/CompiledMaterials/*.filamat` kèm manifest SHA256.

#### M4.3 — Cập nhật `Asset` & `AssetCooker` cho `.filamat`
- **[MODIFY]** `Engine/Source/Runtime/Asset/Public/ProjectContent.h` & `AssetSessionService.h/.cpp`: Đổi `CookedShaderVariant` sang `CookedMaterialPackageDesc` (`.filamat` path + byteSize + SHA256 digest, nạp qua `IAssetByteSource`).
- **[MODIFY]** `Engine/Source/Programs/AssetCooker/Private/Main.cpp` & `Scripts/Build/CookProjectContent.ps1` / `CookLevelStreamingContent.ps1`: Đóng gói `.filamat` vào `Cooked/Materials/` và xác thực closure.

---

### Milestone 5 (M5) — Kiến trúc Render L3 (`RenderBackend` ISP) & `FilamentBackend`

#### M5.1 — Tạo Module Contract `Engine/Source/Runtime/RenderBackend/` (ISP + DIP)
- **[NEW]** `RenderBackendTypes.h`: Generation-checked handles (`MeshHandle`, `TextureHandle`, `MaterialTemplateHandle`, `MaterialInstanceHandle`), `RenderSurfaceDesc`, `MeshSectionRange`, `MeshUploadDesc` (có AABB bounds), `Texture2DDesc`, `SamplerDesc`, `MaterialParamValue` (OCP-ready), `RenderDrawItem`, `RenderFrameView`, `UploadTicket`, `RenderResourceStats`, `DeviceHealth`.
- **[NEW]** 4 Interface hẹp + Facade:
  - `IRenderDevice.h`
  - `IRenderResourceService.h`
  - `ISceneSubmitter.h`
  - `IRenderDiagnostics.h`
  - `IRenderBackend.h`

#### M5.2 — Chuyển đổi `RenderCore`, `Renderer`, `EngineRuntime` & Test Doubles
- **[MODIFY]** `GpuContentStore.h/.cpp`: Dùng `IRenderResourceService` (`CreateMeshAsync` kèm sections + AABB, `CreateTexture2DAsync`, `CreateMaterialTemplate`, `CreateMaterialInstance`); giữ nguyên 100% `ContentPin`, `ReserveSelection`/`CommitSelection`/`ReleaseSelection`, slot overrides, failure attribution, retention observation.
- **[MODIFY]** `SceneRenderer.h/.cpp`: Xóa `ContentBatch`, `SceneConstants` 128-instance UBO, `PipelineHandle`, `BindingSetHandle`, `ICommandList`; gom `std::vector<RenderDrawItem>` tái sử dụng buffer và gọi `ISceneSubmitter::SubmitScene(...)`.
- **[MODIFY]** `EngineRuntime.h/.cpp`: Dùng `RenderBackend::IRenderBackend&`.
- **[NEW]** `Engine/Tests/NullRenderBackend.h` & `Engine/Tests/ResidencyTestBackend.h`; cập nhật `HeadlessHost.h/.cpp` và các test suites.

#### M5.3 — Cài đặt `Engine/Source/Runtime/FilamentBackend/` (Private Containment)
- **[NEW]** `Public/FilamentRenderBackend.h`: Factory duy nhất `CreateFilamentRenderBackend(std::uint64_t deviceEpoch, bool headlessNoop = false)`.
- **[NEW]** `Private/` (nơi duy nhất được `#include <filament/...>`):
  - `FilamentMathBridge.h` (zero-overhead `std::memcpy` 64-byte `Mat4` + `static_assert`).
  - `FilamentDevice.h/.cpp` (`Engine::create(Backend::VULKAN/NOOP)`, `Renderer`, `Scene`, `View`, `Camera`, `SwapChain`, `flushAndWait`).
  - `FilamentResourceManager.h/.cpp` (registries, `VertexBuffer`/`IndexBuffer` + sections, `Texture`, `Material`/`MaterialInstance`, `BufferDescriptor` async upload callbacks, deferred retirement theo `filament::Fence`, budget ledger cho `QueryResourceStats`).
  - `FilamentSceneSync.h/.cpp` (Retained-Sync `objectId -> utils::Entity`, `TransformManager::setTransform`, `RenderableManager::Builder(sectionCount)`, camera `setModelMatrix` + `setCustomProjection`).
  - `FilamentDiagnostics.h/.cpp` (`readPixels` + `Fence` screenshot, lifetime & upload probes).
- **[NEW]** `Engine/Source/Runtime/FilamentBackend/Tests/`: `FilamentResourceManagerTests.cpp`, `FilamentSceneSyncTests.cpp`, `FilamentNoopDeviceTests.cpp`.

---

### Milestone 6 (M6) — `Launcher` Composition Root, Gỡ sạch The Forge & Nghiệm thu Toàn diện

#### M6.1 — Viết lại `Launcher` thành Composition Root
- **[NEW]** `Engine/Source/Programs/Launcher/Private/LauncherApp.cpp`: Nối `Platform` + `FilamentBackend` + `EngineRuntime`; giữ nguyên diagnostic/automation hooks (`JetEngineResources`, `JetEngineLevelMemory`, `JetEngineLifecycleAction`, `JetEngineP2Frame`, `JetEngineInput*`).
- **[DELETE]** `Engine/Source/Programs/Launcher/Private/FoundationHost/**`.

#### M6.2 — Gỡ bỏ The Forge & Cập nhật Build Generators
- **[DELETE]** `Engine/Source/Runtime/GraphicsRHI/**`, `Engine/Source/Runtime/ForgeBackend/**`, `Engine/Content/Shaders/Unlit/**`, `Engine/Foundation/TheForge/**`, `Engine/Tests/NullGraphicsDevice.h`, `Engine/Tests/ResidencyTestDevice.h`.
- **[MODIFY]** `Scripts/Build/JetEngineModules.psd1`, `Scripts/Build/Windows/JetEngineBuild.psd1`, `GenerateJetEngineSolution.ps1`, `Scripts/Build/Android/JetEngineAndroidBuild.psd1`, `GenerateJetEngineAndroidProject.ps1`, `StageAndroidRuntime.ps1`.

#### M6.3 — Cập nhật Governance Validators & Nghiệm thu Chéo
- **[MODIFY]** `Tests/Architecture/verify-foundation-boundary.ps1` (khóa `#include <filament/...>` chỉ trong `FilamentBackend/Private/**`, khóa OS/NDK includes chỉ trong `Platform/Private/**`, cấm toàn bộ `Common_3/` & `TheForge`).
- **[MODIFY]** `Tests/Architecture/verify-forge-math-governance.ps1` → `verify-foundation-governance.ps1` (kiểm tra Constitution 5.0.0, bảo toàn lịch sử 3.0.0 & 4.0.0, ADR-0029..0032, `Core/Public/Math.h` 0-external-dependency).
- **[MODIFY]** `Tests/Validation/JetEngineValidation.psd1` và các integration scripts liên quan.

---

## 5. Lệnh kiểm chứng theo từng cổng

### Governance & Documentation (M1, M6)
```powershell
python Tests/Documentation/test_adr_status.py
python Tests/Documentation/verify-documentation.py
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1 -RunFixtureTests -RequireProductionEntry
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Windows -RunFixtureTests
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Android
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-generated-output.ps1
```

### Native Headless & Module Suites (M2, M3, M4, M5, M6)
```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Fixtures
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -Project Sandbox -CompositionProfile LevelStreaming
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -Project ContentValidation -CompositionProfile LevelStreaming
```

### Filament Foundation & Materials (M4)
```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/BuildFilamentFoundation.ps1 -Platform Windows -Configuration Debug
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/BuildFilamentFoundation.ps1 -Platform Windows -Configuration Release
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/BuildFilamentFoundation.ps1 -Platform Android -Configuration Debug
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/CompileFilamentMaterials.ps1 -Platform All
```

### Windows Vulkan & Android Vulkan Production (M6)
```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/entry-lifecycle-smoke.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/render-surface-reload.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/gpu-production-windows.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/mesh-model-production-windows.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/p1-resource-profile.ps1 -Platform Windows
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-package-validation.ps1
```
