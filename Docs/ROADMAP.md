# JetEngine Roadmap — Từ Runtime Cốt Lõi tới Authoring & Render Level 3D (M7–M12)

> [!NOTE]
> **Tài liệu lộ trình tạm thời (Living Roadmap)**: dùng để theo dõi và chốt phạm vi các chặng M7–M12, có thể cập nhật trong quá trình làm và **xóa hoặc archive** khi hoàn thành.
> Mọi chặng bên dưới đều tuân thủ **Constitution 5.0.0** ([RULES.md](Architecture/RULES.md)): giữ nguyên containment cho `FilamentBackend`/`Platform`, `Core` pure C++ STL, module DAG `Project -> Framework -> Engine`, và không mang code authoring/editor vào runtime shipping hay Android.

---

## 1. Mục tiêu tổng (North Star)

Cho phép user thực hiện trọn vẹn vòng lặp:
1. **Tạo Level mới** (`.jetlevel`) không cần gõ tay UUID hay tọa độ trong TOML.
2. **Import & đưa Object 3D thật** (`.glb`/`.gltf`, texture `.png`/`.jpg`) cùng **Ánh sáng** và **Camera** vào Level, sắp xếp vị trí/xoay/tỉ lệ trực quan.
3. **Lưu & Cook** thành gói chuẩn, sau đó **Load & Render 3D PBR** (có ánh sáng, đổ bóng, bầu trời/IBL) chạy nhất quán trên cả **Windows** và **Android**.

---

## 2. Hiện trạng sau M6 (Baseline trên `main`)

| Hạng mục | Trạng thái hiện tại | Khoảng trống cần lấp |
| --- | --- | --- |
| **Runtime Core / Platform / World / Filament** | `[Implemented]` Vulkan + NOOP, Win64 + Android, 9-phase frame loop, async residency, GPU fence retirement. | Chưa có Light, Shadow, Skybox/IBL, PBR parameter blocks. |
| **Level & Model Schema** | `[Implemented]` `.jetlevel` v2/v3/v4, `.jetmodel` v1, `JETMESH2`/`JETCOOK3`, `PlayLevelManager` streaming. | Mesh/material vẫn tham chiếu bằng UUID thủ công; chưa có component ánh sáng/môi trường. |
| **Asset Cooking** | `[Implemented]` `AssetCooker` + `matc` + `WorldLevelTool`. | Chỉ đọc `.jetsrc` text gõ tay từng đỉnh & pixel; chưa đọc `.glb`/`.gltf` hay `.png`/`.jpg`. |
| **Materials** | `[Implemented]` [UnlitColor.mat](../Engine/Content/Materials/UnlitColor.mat), [UnlitTextured.mat](../Engine/Content/Materials/UnlitTextured.mat). | Thiếu `StandardPbr.mat` (albedo, metallic, roughness, normal, emissive). |
| **Viewer & Authoring UX** | `[Minimal]` CLI `WorldLevelTool` + sửa TOML thủ công; `Sandbox` là test harness streaming. | Chưa có Free/Orbit Camera, chưa có Level Viewer mở theo đường dẫn, chưa có GUI Level Editor. |

---

## 3. Kiến trúc luồng Author -> Cook -> Runtime

```mermaid
flowchart LR
    subgraph HostOnly["Windows Host Tools (Không vào Android/Shipping)"]
        GLTF["Raw Art ngoài Content (.glb/.gltf, .png/.jpg, .hdr)"] --> AC["M7/M8: AssetCooker Importer (Unreal-style)"]
        AC -->|"Giải nén tại đúng folder chọn (0 file .meta)"| SRC["Content/ (.jetmesh, .jettex, .jetmat, .jetmodel, .jetenv, .jetlevel)"]
        ED["M10: Level Editor (L7 Host App)"] <-->|"Đọc / Ghi trực tiếp"| SRC
        SRC --> WLT["WorldLevelTool + AssetCooker + matc + cmgen"]
    end

    WLT -->|"Cooked Package (JETCOOK2/3 + .filamat)"| RT

    subgraph RT["Runtime (Win64 + Android)"]
        L6["L6: GameFramework & SceneFramework (M8 Lights, M9 FreeCam)"]
        L5["L5: World (Entities, Transforms, Lights)"]
        L3["L3: RenderScene -> FilamentBackend (M8 PBR, Shadows, IBL/Skybox)"]
        L6 --> L5 --> L3
    end
```

---

## 4. Chi tiết từng Milestone

### M7 — Content Pipeline 3D kiểu Unreal (`glTF 2.0 / .glb` + 1 Asset = 1 File, Không `.meta`) `[Hoàn thành]`

**Mục tiêu**: User import một file `.glb`/`.gltf` (hoặc ảnh `.png`/`.jpg`) từ bên ngoài vào đúng thư mục đích trong `Content/` theo mô hình **gần giống Unreal Engine**: giải nén thành các Engine Asset tự chứa (không có file `.meta` rời), tham chiếu bằng đường dẫn dễ đọc, không phải gõ tay `.jetsrc` hay nhớ UUID.

- **Nguyên tắc UX & tổ chức file (chống nhầm lẫn)**:
  1. **1 Asset = 1 File (0 file `.meta`)**: Nhúng trực tiếp `assetId` (UUID ổn định) và `importSource` (đường dẫn nguồn để Re-import) vào header của chính file asset; bỏ hẳn file sidecar `.meta` rời kiểu Unity.
  2. **Import ở đâu, ra đúng ở đó**: User chọn thư mục đích nào (ví dụ `Content/Art/3D/`) thì các asset tách ra nằm **phẳng ngay tại đúng thư mục đó** — tuyệt đối không tự tạo thư mục lạ (`Props/`, `Meshes/`, `Materials/`...). Chỉ tạo subfolder khi user bật cờ tùy chọn tường minh (cho các gói model lớn).
  3. **Đơn giản khi vật thể đơn giản**:
     - `.glb` có **1 mesh đơn** (ví dụ `Chair.glb`) -> chỉ sinh `Chair.jetmesh` (+ `M_*.jetmat`, `T_*.jettex` nếu có). Đặt/kéo thẳng `Chair.jetmesh` lên `.jetlevel` (giống `StaticMesh` trong Unreal, không sinh thừa `.jetmodel`).
     - `.glb` có **nhiều mesh/node ghép theo cây** (ví dụ `MedievalHouse.glb`) -> sinh các `.jetmesh` + `.jetmat` + `.jettex` kèm `MedievalHouse.jetmodel` để đặt cả cụm 1 lần.
  4. **File nguồn thô nằm ngoài `Content/`**: Nếu user lỡ copy trực tiếp `.glb`/`.png` vào `Content/Art/3D/`, tool phát hiện & gợi ý Import vào ngay thư mục đó, đồng thời bỏ qua file thô lúc Cook để không gây lỗi build.
- **5 loại Engine Asset tự chứa trong `Content/`**:
  - **`.jetmesh`** *(Binary)*: header chứa `assetId`, `importSource`, material slot defaults (`path` -> `.jetmat`) + geometry (`pos`, `normal`, `tangent`, `uv0`, indices, `1..32` sections).
  - **`.jettex`** *(Binary)*: header chứa `assetId`, `importSource`, `colorSpace` (`sRGB`/`Linear`), cấu hình mipmap/sampler + dữ liệu ảnh nguồn (lúc Cook mới sinh mipmap & nén theo từng nền tảng Win64/Android).
  - **`.jetmat`** *(TOML text)*: `assetId`, shader target, thông số PBR + đường dẫn trỏ tới `.jettex`.
  - **`.jetmodel`** *(TOML text)*: `assetId`, cây `[[nodes]]` (transform cha–con, node trỏ tới `.jetmesh` và override `.jetmat` theo đường dẫn).
  - **`.jetlevel`** *(TOML text)*: `assetId`, đặt trực tiếp `.jetmesh` hoặc `.jetmodel`, camera, (và sau M8 là lights/environment) bằng đường dẫn `Content/...`.
- **Phạm vi kỹ thuật cần làm**:
  1. **glTF 2.0 / `.glb` & Image Importer (`AssetCooker` host tool)**:
     - Đọc mesh primitives -> sinh `.jetmesh` (đủ `pos3, normal3, tangent4, uv2` để sẵn sàng cho Normal Map ở M8; kiểm tra nâng cấp `JETMESH2` nếu cần mang tangent qua bước cook).
     - Đọc texture nhúng/rời (`.png`, `.jpg`) -> sinh `.jettex` (tự nhận diện `sRGB` cho BaseColor/Emissive và `Linear` cho MetallicRoughness/Normal); khi Cook -> RGBA8 + chuỗi mipmap.
     - Tự sinh `.jetmat` (và `.jetmodel` nếu multi-node) ngay tại thư mục đích; hỗ trợ **Re-import** giữ nguyên `assetId` và không ghi đè các chỉnh sửa trên `.jetmat`/`.jetmodel`.
  2. **Bỏ `.meta` & chuyển sang Path-based Authoring (`SceneFramework`, `WorldLevelTool`, `AssetCooker`)**:
     - Nhúng `assetId` vào header `.jetlevel` và `.jetmodel`, di trú fixture trong `Projects/Sandbox/Content/` (bỏ `.meta` và cho phép tham chiếu bằng path `Content/...`).
     - `WorldLevelTool` tự resolve đường dẫn -> `AssetId` khi validate & cook; `WorldLevelTool move` tự động cập nhật lại các tham chiếu path khi đổi tên/di chuyển asset.
- **Modules chạm tới**: `AssetCooker`, `Asset`, `SceneFramework`, `WorldLevelTool` (tầng runtime `JETCOOK1/2/3`, `World`, `FilamentBackend` giữ nguyên hợp đồng).
- **Tài liệu governance**: **Bắt buộc 1 ADR ngắn** (cập nhật quy ước authoring từ `.meta` của `ADR-0025`/`ADR-0028` sang Unreal-style self-contained assets `.jetmesh`/`.jettex`/`.jetmat`/`.jetmodel`/`.jetlevel`, và ghi rõ định dạng tangent nếu mở rộng cooked mesh).
- **Definition of Done**:
  - Import 1 `.glb` đơn (`Chair.glb`) vào `Content/Art/3D/` -> sinh đúng `Chair.jetmesh` + `.jetmat` + `.jettex` (0 file `.meta`, không tự tạo folder lạ) và đặt thẳng `Chair.jetmesh` vào `.jetlevel`.
  - Import 1 `.glb` nhiều node/material -> sinh `.jetmodel` + các `.jetmesh`/`.jetmat`/`.jettex`, đặt vào `.jetlevel` chỉ bằng đường dẫn, Re-import giữ nguyên `assetId` & chỉnh sửa `.jetmat`.
  - Cook & render lên được trên Win64, pass `Scripts/Verify.ps1 -Tier PR` và `WorldLevelTool` / `AssetCooker` tests.

---

### M8 — Rendering 3D PBR + Ánh sáng (Lights, Shadows) + SkyLight / IBL kiểu Unreal `[Đã triển khai — chờ duyệt visual smoke check ADR-0034]`

**Mục tiêu**: Biến cảnh từ "hình phẳng unlit trên nền đen" thành cảnh 3D chuẩn PBR có ánh sáng vật lý, đổ bóng, bầu trời/IBL và trải nghiệm đặt đèn/môi trường trực quan như Unreal Outliner.

- **Nguyên tắc UX kiểu Unreal đã chốt**:
  1. **Mọi thứ trong cảnh đều là Node/Component trong `.jetlevel`**: Không giấu thiết lập ánh sáng môi trường vào tab ẩn; `DirectionalLight`, `PointLight`, `SpotLight`, và **`SkyLight`** đều nằm chung trên cây `[[nodes]]` của `.jetlevel`. Xoay hướng nắng hay xoay nền trời/IBL bằng chính `Transform.rotation` của node đó.
  2. **Master Material -> Material Instance**: Engine biên dịch sẵn Master Material bằng `matc`; file `.jetmat` của user đóng vai trò **Material Instance** (chỉ giữ thông số + đường dẫn `.jettex`, không cần biên dịch lại shader).
  3. **Mặc định sáng đẹp ngay khi tạo Level mới**: Engine kèm sẵn `Engine/Content/Environments/DefaultDaylight.jetenv` + bật sẵn **ACES Filmic Tone Mapping** và `exposureEv100` mặc định trên `CameraComponent`.
  4. **Đơn vị ánh sáng vật lý nhất quán (Unreal + Filament)**: `DirectionalLight` dùng **Lux** (có CSM shadow), `PointLight`/`SpotLight` dùng **Lumens** + `falloffRadius` (+ `innerConeDeg`/`outerConeDeg` cho Spot).
  5. **Texture ở M7–M8 giữ RGBA8 + mipmaps lúc Cook**: `.jettex` lưu ảnh gốc (giống `.uasset`), nên sau này nâng cấp bước Cook sang nén GPU KTX2 (BC7 Win64 / ASTC Android) ở M12 mà user **không phải sửa hay re-import asset**.
- **Phạm vi kỹ thuật cần làm**:
  1. **PBR Materials (`Engine/Content/Materials/` + `Asset` + `FilamentBackend`)**:
     - Thêm Master Material `StandardPbr.mat` (`Opaque` / `Masked`) và `StandardPbrTransparent.mat` (`Translucent` / `BLEND` cho kính, nước, vật bán trong suốt — tận dụng depth sorting của Filament).
     - Hỗ trợ đầy đủ kênh glTF 2.0 Metallic-Roughness:
       - `baseColorFactor` + `baseColorMap` (sRGB)
       - `metallicFactor`, `roughnessFactor` + `metallicRoughnessMap` (Linear)
       - `normalMap` + `normalScale`, `occlusionMap` + `occlusionStrength`
       - `emissiveFactor` + `emissiveMap` (sRGB)
       - `alphaMode` (`OPAQUE`, `MASK` + `alphaCutoff`, `BLEND`)
     - Mở rộng cooked material descriptor để truyền parameter scalars + texture bindings tổng quát (thay vì hardcode 2 variant Unlit).
  2. **Environment Asset `.jetenv` & `cmgen` Cook (`AssetCooker` + `Asset` + `FilamentBackend`)**:
     - Bổ sung loại asset tự chứa thứ 6: **`.jetenv`** (1 file duy nhất, 0 file `.meta`, import từ ảnh HDRI `.hdr`/`.exr`).
     - Lúc Cook, `AssetCooker` chạy `cmgen` của Filament sinh dữ liệu Skybox + prefiltered IBL (`IndirectLight`) đóng gói vào cooked package (chạy nhẹ trên cả Win64 & Android).
     - Đóng gói sẵn `Engine/Content/Environments/DefaultDaylight.jetenv`.
  3. **Lighting, Shadows, SkyLight & Tone Mapping (`RenderBackend`, `RenderCore`, `Renderer`, `FilamentBackend`)**:
     - Mở rộng `RenderScene` packet mang theo danh sách Lights có ngân sách rõ ràng (`DirectionalLight` chính với CSM shadows + tối đa `N` `PointLight`/`SpotLight`), `SkyLight` (environment asset / solid color, intensity, rotation, `showSkybox`), và camera `exposureEv100`.
     - `FilamentSceneSync` ánh xạ sang `filament::LightManager`, shadow options, `filament::Skybox`, `filament::IndirectLight`, ACES tone mapping + camera exposure.
     - Giữ nguyên bất biến: zero Filament header leak ra ngoài `FilamentBackend/Private/**`.
  4. **Gameplay & Level Integration (`World`, `GameFramework`, `SceneFramework`, `WorldLevelTool`)**:
     - Thêm light & skylight technical slots trong `World` / extraction sạch sang `RenderSceneBuilder`.
     - Thêm `DirectionalLightComponent`, `PointLightComponent`, `SpotLightComponent`, `SkyLightComponent` trong `GameFramework`, và `exposureEv100` trên `CameraComponent`.
     - Mở rộng `.jetlevel` (Schema 5) cho phép khai báo trực tiếp các component ánh sáng & `SkyLight` trên `[[nodes]]`.
- **Cố ý chưa làm ở M8 (Non-goals để giữ gọn & mượt trên Mobile)**:
  - Chưa làm Baked Lightmap / Lumen GI động, Material Node Graph, Procedural `SkyAtmosphere`, Volumetric Fog, hay chuỗi Post-Processing nặng (Bloom/SSAO/SSR).
- **Modules chạm tới**: `AssetCooker`, `Asset`, `RenderBackend`, `RenderCore`, `Renderer`, `FilamentBackend`, `World`, `GameFramework`, `SceneFramework`, `WorldLevelTool`.
- **Tài liệu governance**: **Bắt buộc 1 ADR** (mở rộng hợp đồng `RenderScene` / `ISceneSubmitter` / `World` extraction / material & `.jetenv` wire format).
- **Definition of Done**:
  - Một `.jetlevel` mẫu (Schema 5) có mặt sàn + 2–3 model glTF PBR (có cả `Opaque`, `Masked`, và `Translucent`) + 1 `DirectionalLight` (đổ bóng CSM) + 1 `PointLight` + 1 `SkyLight` (`DefaultDaylight.jetenv` hoặc `.hdr` tự import).
  - Render đúng màu (ACES), ánh sáng vật lý, phản xạ IBL và bóng đổ trên cả **Windows Vulkan** và **Android Vulkan** (`Scripts/Verify.ps1 -Tier Release`).

---

### M9 — Interactive Level Viewer + Free/Orbit Camera + Vòng lặp chạy nhanh

**Mục tiêu**: User có thể chạy 1 lệnh duy nhất để mở bất kỳ `.jetlevel` nào, bay tự do trong thế giới 3D để kiểm tra vật thể & ánh sáng, và reload nhanh khi chỉnh sửa.

- **Phạm vi công việc**:
  1. **Camera Controller (`GameFramework` / `Sandbox`)**:
     - Xây dựng `FreeCameraComponent` (dùng `InputSnapshot`: giữ chuột phải + di chuột để xoay yaw/pitch, `WASD`/`QE` để bay, cuộn chuột để đổi tốc độ, `Shift` để tăng tốc) và chế độ `OrbitCamera` xoay quanh điểm focus.
     - Kiểm tra mouse delta / cursor lock trên `Platform/Private/Windows` (nếu thiếu relative mouse delta khi giữ chuột phải, bổ sung sạch trong `Platform/Private/Windows` theo `ADR-0014`/`0019`).
  2. **Mở Level linh hoạt (Level Viewer Mode)**:
     - Hỗ trợ truyền `--level Content/Levels/MyLevel.jetlevel` (hoặc chọn từ danh sách level trong package) khi chạy `Sandbox`, thay vì phải sửa `DefaultEngine.ini`.
     - Thêm 1 script tiện ích (ví dụ `Scripts/RunLevel.ps1 -Level <path>`) tự động `validate -> cook incremental -> launch` trong 1 bước.
  3. **Live Reload (Windows Debug)**:
     - Phím tắt `F5` (hoặc file watcher) tự động recook `.jetlevel` đang mở và gọi `PlayLevelManager::OpenLevel` reload lại ngay trong cửa sổ đang chạy (giữ nguyên vị trí camera).
- **Modules chạm tới**: `Platform` (nếu cần bổ sung relative mouse/wheel), `GameFramework`, `Sandbox`, `Scripts/`.
- **Tài liệu governance**: 1 Design Note trong `Docs/Designs/`.
- **Definition of Done**:
  - User tạo/sửa `.jetlevel`, chạy 1 lệnh, bay tự do bằng WASD + chuột quanh các object PBR trong level, sửa vị trí 1 object trong file rồi bấm `F5` thấy cập nhật ngay.

---

### M10 — Minimal Visual Level Editor (Windows Host App)

**Mục tiêu**: User không cần sửa TOML bằng tay nữa — có giao diện trực quan để tạo level mới, kéo thả model từ Asset Browser vào cảnh 3D, kéo Gizmo chỉnh Transform, đặt đèn/camera, bấm **Save** (ghi ra đúng `.jetlevel` chuẩn) và **Play**.

- **Nguyên tắc kiến trúc bắt buộc**:
  - Editor là **Host-only App** ở tầng L7 (ví dụ `Tools/LevelEditor` hoặc `Projects/Editor`), tuyệt đối **không** thêm dependency UI (như ImGui) vào các module runtime `L1–L6` hay bản build Android.
  - **Single Source of Truth**: Editor đọc & ghi trực tiếp `.jetlevel` / `.jetmodel` thông qua `SceneFramework` + `WorldLevelTool` (canonical TOML). File Editor lưu ra phải cook và chạy được y hệt trên Android.
- **5 tính năng cốt lõi (MVP — không ôm đồm)**:
  1. **Viewport 3D + Camera Editor**: Render scene trực tiếp qua `FilamentBackend` + lưới mặt phẳng (grid) + Free/Orbit camera từ M9.
  2. **Object Picking & Transform Gizmo**: Click chọn object trong viewport (ray-AABB / ray-mesh picking), kéo thả Gizmo **Translate / Rotate / Scale** (Local/World space).
  3. **Scene Hierarchy Panel**: Xem cây object/component, `Create Empty / Model / DirectionalLight / PointLight / Camera`, `Duplicate`, `Delete`, `Rename`, kéo thả đổi `Parent`.
  4. **Inspector Panel**: Chỉnh `Transform`, gán/đổi `Model`/`Mesh`, override `Material` theo slot, chỉnh thuộc tính `Light` (màu, cường độ, shadow) và `Camera` (FOV, near/far), bật/tắt `visible`.
  5. **Asset Browser & Toolbar**: Duyệt thư mục `Content/` (`.jetlevel`, `.jetmodel`, `.jetmat`), kéo thả model vào Viewport, nút **`Import .glb`**, **`New / Open / Save Level`**, **`Undo / Redo`** (command stack cơ bản), và nút **`Play / Stop`** (chạy thử bằng chính runtime `PlayWorld`).
- **Tài liệu governance**: **Bắt buộc 1 ADR** cho kiến trúc Host Editor (cách render UI overlay với `FilamentBackend` mà không phá vỡ containment, biên picking/bounding-box ở `World`/`RenderCore`).
- **Definition of Done**:
  - Một user mới mở Editor -> bấm `New Level` -> bấm `Import .glb` -> kéo thả 3 object lên viewport -> kéo Gizmo sắp xếp -> thêm 1 `DirectionalLight` + `Camera` -> bấm `Save` -> bấm `Play` -> và cùng `.jetlevel` đó build/chạy được trên Android.

---

### M11 & M12 — Mở rộng Gameplay & Engine Subsystems (Sau khi vòng lặp Level hoàn chỉnh)

Khi M7–M10 đã xong, mọi tính năng engine tiếp theo đều có sẵn sân chơi trực quan để dựng cảnh và kiểm thử:

| Milestone | Subsystem (từ `CAPABILITY-MAP.md`) | Giá trị mang lại |
| --- | --- | --- |
| **M11** | **`PhysicsCore` (L3)** + **`AudioCore` (L3)** | Va chạm, Rigid Body, Trigger, Raycast vật lý (nâng cấp luôn picking cho Editor), âm thanh 2D/3D trong level. |
| **M12** | **`Animation` (L3/L6)** + **`CharacterFramework` (L6)** + **`ScriptingFramework` (L6)** + **Texture Compression (KTX2/BC7/ASTC) & GPU Streaming** | Skeletal mesh & animation import từ glTF, điều khiển nhân vật đi lại trong level, logic gameplay scriptable, tối ưu VRAM/kích thước gói Android, **Chunked Multi-Frame Split Upload** cho asset đơn lẻ > 8 MiB PC / > 4 MiB Android (đúng `Docs/Validation/resource-budgets.md`) và **Distance-based Texture Mip Streaming**. |

---

## 5. Tổng quan lịch trình phụ thuộc

| Chặng | Trọng tâm | Trạng thái thiết kế | ADR / Design Note | Verification Tier |
| --- | --- | --- | --- | --- |
| **M7** | `glTF 2.0 / .glb` + Unreal-style 1 Asset = 1 File (không `.meta`) + Path Authoring | **Hoàn thành** | [ADR-0033](Architecture/Decisions/0033-self-contained-assets-and-gltf-pipeline.md) (Accepted) + [Design Note](Designs/m7-gltf-content-pipeline.md) (Shipped) | `-Tier PR` |
| **M8** | PBR (`Opaque`/`Masked`/`Translucent`) + Node Lights & `SkyLight` (`.jetenv` + `cmgen`) + ACES | **Đã chốt** | **ADR bắt buộc** | `-Tier Release` (Win64 + Android) |
| **M9** | Free/Orbit Camera + Level Viewer + Reload nhanh | *Bàn chi tiết sau M7–M8* | Design Note | `-Tier PR` |
| **M10** | Minimal Visual Level Editor (Windows Host) | *Bàn chi tiết sau M7–M8* | **ADR bắt buộc** | `-Tier PR` + Editor tests |
| **M11** | `PhysicsCore` + `AudioCore` | Dự kiến | ADR cho từng L3 module | `-Tier Release` |
| **M12** | `Animation` + `Character` + `Scripting` + KTX2 (BC7/ASTC) | Dự kiến | ADR cho từng subsystem | `-Tier Release` |

---

## 6. Các điểm đã chốt & điểm để lại bàn sau M7–M8

### Đã chốt cho giai đoạn M7–M8
- **Thứ tự thực hiện**: Làm **M7 (`glTF` + Unreal-style Asset Pipeline)** trước -> **M8 (PBR + Lights + Shadows + SkyLight/IBL)**.
- **Texture format M7–M8**: `.jettex` giữ ảnh nguồn; bước Cook xuất **RGBA8 + mipmaps** (đơn giản, chạy ngay Win64 & Android), nâng cấp nén GPU **KTX2 (BC7/ASTC)** ở M12 mà không cần re-import.
- **Platform boundary**: Host Importer/Cooker chạy trên **Windows**; **Android** chỉ chạy runtime load gói đã cook.

### Để lại bàn chi tiết sau khi xong M7–M8
1. **M9 (Level Viewer)**: Trải nghiệm camera bay/orbit, CLI `--level`, hot-reload `F5`.
2. **M10 (Level Editor)**: Chọn công nghệ UI (Dear ImGui native vs. phương án khác) và chốt phạm vi MVP (picking, gizmo, asset browser, play-in-editor).
3. **GPU Chunked Split Upload & Mip Streaming (M8/M12)**: Hiện `GpuContentStore` đã hỗ trợ hoãn (defer) các asset dư sang frame kế tiếp khi chạm trần `8 MiB/frame` (PC) / `4 MiB/frame` (Android). Cần triển khai triệt để **Chunked Multi-Frame Split Upload** trong `FilamentResourceManager` (`setBufferAt` / `setImage` từng lát `<= 8 MiB` theo đúng `Docs/Validation/resource-budgets.md`) cho tài nguyên đơn lẻ > 8 MiB (texture 2K/4K RGBA8, mesh nặng), kết hợp **KTX2 (BC7/ASTC)** và **Distance-based Texture Mip Streaming** ở M12.
