# Thứ tự phát triển workflow sử dụng JetEngine

Ngày khảo sát/cập nhật: 2026-11-07. Phạm vi: component framework, camera,
mesh/model, import và authoring cho người dùng engine.

**Trạng thái: đề xuất để thảo luận.** Tài liệu ghi lại kết quả khảo sát và thứ tự
phát triển dự kiến; không thay thế contract hiện tại, không phải ADR đã được chấp
nhận và không xác nhận các hạng mục đề xuất đã được triển khai.

**Hướng sản phẩm đã được người dùng làm rõ:** xây hệ component mở rộng được,
cho phép thêm/gỡ động vào PlayObject và người dùng viết loại component riêng.
Phương án chỉ bổ sung các capability cố định không đáp ứng đầy đủ mục tiêu này.
Thiết kế cụ thể nằm trong
[ADR-0027 đã Accepted](../Architecture/Decisions/0027-extensible-playobject-components.md).
Chủ repository đã chấp thuận tường minh toàn bộ ADR cho các phạm vi owner ngày
2026-11-07; yêu cầu sản phẩm ban đầu không được dùng để suy ra phê duyệt đó.
Implementation, layout và bằng chứng nghiệm thu vẫn là công việc Feature 014.

Spec theo hướng này:
[014-playobject-components](../../specs/014-playobject-components/spec.md).
Feature gồm component foundation, scene/mesh/camera adapters và component
authoring; material sections/model composition, importer và project tools tiếp
tục là các bước sau. (Cập nhật trạng thái 2026-11-18: [014-playobject-components](../../specs/014-playobject-components/closure.md) và [015-mesh-model-composition](../../specs/015-mesh-model-composition/evidence/traceability.md) đã hoàn thành phần component foundation, sectioned meshes, material slots và model composition trong phạm vi Windows/MuMu; importer glTF/GLB và ProjectTool vẫn là bước sau.)

## 1. Mục tiêu

Người dùng có thể tạo project, import model của họ, đặt nhiều instance vào Level,
cấu hình camera, thêm hành vi gameplay khi cần, rồi cook/package và chạy bằng
công cụ/API công khai của engine.

Scene mẫu là bài nghiệm thu cho workflow này. Việc dựng thêm hình học hoặc
hardcode nội dung trong Sandbox chưa đủ để chứng minh người dùng có thể dùng
engine độc lập.

Code/CLI và dữ liệu authoring có thể là giao diện đầu tiên; editor đồ họa không
phải điều kiện để bắt đầu cung cấp workflow sử dụng engine.

## 2. Hiện trạng đã xác định

| Hệ thống | Đã có | Khoảng trống liên quan |
| --- | --- | --- |
| World/Level | Một simulation World, mở main Level, additive load/unload, preload và visibility | Chưa có model/prefab composition để đặt lặp lại một cụm nhiều phần |
| PlayObject | Identity, lifecycle C++, transform, visual và quyền truy cập Level | Chưa có component framework cho loại do người dùng viết, thêm/gỡ động và cấu hình qua dữ liệu |
| Mesh rendering | Vertex/index buffer, normal/UV, depth reverse-Z, GPU residency và batch nhiều instance | Một visual chỉ tham chiếu một mesh và một material; chưa có material-slot/submesh authoring |
| Đặt object bằng dữ liệu | Type dựng sẵn jet.scene.object có thể mang visual; không cần class riêng cho mỗi mesh | Dữ liệu hiện còn đơn giản, chưa mô tả đầy đủ compound model |
| Camera | Chọn viewpoint, transform, FOV, near/far, perspective và aspect theo surface | Chưa có Camera type dùng sẵn, cấu hình camera độc lập và controller quan sát dùng chung |
| Content pipeline | AssetId/ContentKey, cooked catalog, dependency/package closure, CPU/GPU lifetime | Chưa có import/reimport model thông thường |
| Cooker | Nhận .jetsrc chứa vertex/index, pixel RGBA và lựa chọn material | Mỗi input là bộ một mesh/texture/material; chưa đọc trực tiếp glTF/GLB/FBX hay ảnh PNG/JPEG |
| Material | Unlit màu kiểm chứng và unlit texture | Chưa có hệ material cho model thực với nhiều slot và các thông số cần thiết |
| Project workflow | Hai project tiêu thụ độc lập và build/cook scripts | Blank3D mới là structural template; ProjectTool còn planned |

Các phân biệt cần giữ:

- PlayObject hiện gần một Actor tối giản, không phải một script component có
  thể gắn tùy ý vào một object khác. ScriptingFramework vẫn planned.
- Trong đường authoring managed hiện tại, một PlayObject có một backing Entity
  và không có visual hoặc có một cặp mesh/material.
- Một mesh asset có thể được nhiều instance dùng chung. Không cần tạo một class
  PlayObject cho từng loại tường, sàn hay đạo cụ.
- World ở tầng thấp có thể render entity không đi qua PlayObject. Đường
  .jetlevel/LevelStreaming hiện tạo population qua managed PlayObject.
- World đã có transform hierarchy và SetParent; khả năng này chưa thành
  workflow attachment/composition đầy đủ ở API authoring của Framework.
- MainCamera trong DefaultEntry hiện là tên của một jet.scene.object được chọn
  làm viewpoint. Khi viewpoint không còn hợp lệ, runtime vẽ frame không có
  drawable; không tự chuyển sang camera khác.
- Một file model có thể chứa nhiều mesh, primitive, material và node; không được
  mặc định một file model tương đương một mesh hoặc một PlayObject.
- LevelStreaming hiện chỉ có một instance cho mỗi Level asset. Không dùng
  streaming Level thay cho model/prefab instance; transformed instances vẫn
  deferred trong contract hiện tại.

Nguồn hiện trạng:

- [PlayObject](../../Framework/Source/GameFramework/Public/PlayObject.h),
  [PlayVisual/PlayViewpoint](../../Framework/Source/GameFramework/Public/PlayTypes.h),
  [managed record](../../Framework/Source/GameFramework/Private/PlayWorldState.h).
- [SceneObject codec](../../Framework/Source/SceneFramework/Private/WorldTypeRegistry.cpp),
  [LevelDocument](../../Framework/Source/SceneFramework/Public/LevelDocument.h),
  [World](../../Engine/Source/Runtime/World/README.md).
- [View extraction](../../Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp),
  [view mathematics](../../Engine/Source/Runtime/RenderCore/Public/ViewMatrices.h).
- [AssetCooker](../../Engine/Source/Programs/AssetCooker/Private/Main.cpp),
  [cook composition](../../Scripts/Build/CookLevelStreamingContent.ps1),
  [cooked-content contract](../Architecture/Contracts/cooked-content.md).
- [Level-management contract](../Architecture/Contracts/level-management.md),
  [Blank3D](../../Templates/Blank3D/README.md),
  [ProjectTool](../../Engine/Source/Programs/ProjectTool/README.md).

## 3. Bài học áp dụng từ Unreal

Unreal được dùng để tham khảo cách phân vai:

- Actor là đối tượng được đặt/spawn trong Level và mang hành vi gameplay;
  Component cung cấp khả năng cụ thể. Asset mesh và instance biểu diễn mesh
  được phân biệt.
- CameraComponent giữ thông số camera, CameraActor cho phép đặt camera độc lập,
  CameraManager quyết định view cuối cùng.
- Import chuyển file nguồn thành asset. Import asset và import cả scene là hai
  nhu cầu khác nhau; reimport cần giữ lại lựa chọn pipeline và xử lý thay đổi.

JetEngine tiếp tục giữ handle-based identity, explicit ownership, entity storage
và RenderScene snapshot. Không đưa UObject, reflection, codegen hoặc GC vào
thiết kế.

Tài liệu tham khảo chính thức:

- [Actors](https://dev.epicgames.com/documentation/en-us/unreal-engine/actors-in-unreal-engine).
- [Components](https://dev.epicgames.com/documentation/en-us/unreal-engine/components-in-unreal-engine).
- [Camera](https://dev.epicgames.com/documentation/en-us/unreal-engine/cameras-in-unreal-engine).
- [FBX Static Mesh Pipeline](https://dev.epicgames.com/documentation/unreal-engine/fbx-static-mesh-pipeline-in-unreal-engine?lang=en-US).
- [Interchange import/reimport](https://dev.epicgames.com/documentation/en-us/unreal-engine/importing-assets-using-interchange-in-unreal-engine).
- [glTF 2.0 specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html).

Các mục dưới là đề xuất cho JetEngine, không phải khẳng định Unreal yêu cầu cùng
thứ tự hoặc cùng cấu trúc triển khai.

## 4. Thứ tự phát triển đề xuất

| Giai đoạn | Kết quả cần đạt | Phụ thuộc |
| --- | --- | --- |
| 0 | Đã chấp thuận và đồng bộ quyết định về component | ADR-0027 Accepted; T001–T002 |
| 1 | Component framework mở rộng được, thêm/gỡ động và lifecycle an toàn | 0 |
| 2 | SceneComponent, mesh/camera built-in và tương thích API cũ | 1 |
| 3 | Authoring/cook component graph bằng Level schema mới | 1, 2 |
| 4 | Mesh sections/material slot và model composition dùng component | 2, 3 |
| 5 | Import/reimport static model vào asset pipeline | 3, 4 |
| 6 | Project/template/công cụ tạo thành workflow sử dụng độc lập | 1–5 |
| 7 | Nghiệm thu toàn bộ workflow bằng project/content do người dùng author | 1–6 |
| 8 | Ánh sáng cơ bản, culling và hiệu năng trên content thực | 7 |

### Giai đoạn 0 — Chốt contract trước khi triển khai

[ADR-0027](../Architecture/Decisions/0027-extensible-playobject-components.md) đã
được chấp thuận và đồng bộ thành hợp đồng mục tiêu. Các mục dưới mô tả phạm vi
quyết định; chưa xác nhận public API/runtime đã được triển khai.

Cần quyết định:

- Phân biệt PlayComponent không có transform với SceneComponent có transform.
- Một PlayObject sở hữu component độc lập với cây attachment giữa SceneComponent.
- Người dùng đăng ký/thêm/tìm/gỡ component riêng mà không sửa engine type switch.
- Callback-created component đi qua Pending và được dispatch tại safe boundary;
  không biến ref Pending thành pointer dùng ngay.
- Quy tắc root, cleanup/failure, giới hạn aggregate và migration API/Level cũ.

**Điều kiện hoàn thành:** có workflow người dùng cụ thể và ADR được chấp nhận cho
các thay đổi cross-module, public lifecycle, ownership hoặc persistent format.
Tài liệu roadmap này không thay thế bước đó.

### Giai đoạn 1 — Component framework trước

Xây PlayComponent ở GameFramework, dùng identity/ObjectTable hiện có. Cung cấp
đăng ký type do người dùng viết, AddComponent, lookup theo ref/key/type, checked
borrow, update control và RequestRemoveComponent.

Component có đúng một PlayObject owner. Non-spatial component không cần Entity
hoặc transform. Lifecycle Prepare/Start/Update/Stop/Release được dispatcher gọi;
người dùng không tự viết vòng lặp component trong project.

Thêm/gỡ từ callback phải an toàn: cohort hữu hạn, không invalid iterator hoặc
borrow, không callback reentrant từ Add/Remove, và cleanup chỉ sau khi author
stack unwind. Owner/Level đóng phải dọn đầy đủ mọi component.

**Điều kiện hoàn thành:** hai loại component gameplay do project viết, ngoài
built-ins, được tái sử dụng trên các owner khác nhau và thêm/gỡ lúc runtime qua
cùng API công khai. Chúng là bằng chứng cần xây, chưa phải consumer đã có.

### Giai đoạn 2 — Scene, mesh và camera components

SceneComponent cung cấp transform/attachment. StaticMeshComponent và
CameraComponent dùng cơ chế chung này; chúng không phải các ngoại lệ cho phép
bỏ qua component framework.

Root component bọc backing Entity hiện tại của PlayObject. Tách quyền sở hữu
component khỏi cây transform; behavior component không bị gắn vào root.
Kiểm chứng parent/cycle, KeepLocal/KeepWorld và remove/cascade theo ADR.

Mesh adapter đầu tiên dùng mesh/material và GPU residency hiện có. Camera
adapter dùng perspective/viewpoint hiện có, có cấu hình riêng và được chọn làm
active view rõ ràng. Thêm CameraComponent không tự chiếm camera đang dùng.

Giữ visual/viewpoint cũ qua compatibility path được chỉ rõ, không render trùng,
không sửa toàn bộ material con khi gọi API legacy. Controller quan sát dùng
input cấu hình được; không hardcode WASD của Sandbox xuống Core/World.

**Điều kiện hoàn thành:** một PlayObject ghép behavior, nhiều mesh và camera;
thay đổi transform/visibility hoặc gỡ component/Level cho kết quả đúng. Material
slots/PBR chưa được coi là hỗ trợ chỉ vì đã có StaticMeshComponent.

### Giai đoạn 3 — Component authoring trong Level

Bổ sung explicit component codecs và Level schema mới theo ADR, với type key,
dataVersion, local key, settings và parent cho scene component. Runtime nhận
cooked configuration; host tool parse/validate source.

Type/parent/cycle/dependency/capacity sai phải được phát hiện trước gameplay
construction trong required startup. Giữ Level-v1/v2 và eager/Legacy compatibility;
không đổi nghĩa bytes cũ hoặc âm thầm migrate source.

**Điều kiện hoàn thành:** người dùng cấu hình cùng loại component trong Level
hoặc thêm bằng code; cả hai đi qua cùng registration, lifecycle và cleanup.

### Giai đoạn 4 — Mesh sections và model composition

Cung cấp model composition bằng component graph, không cần viết class gameplay
riêng cho từng mesh. Mở rộng geometry sections/material slot và per-instance
overrides bằng contract/format được review riêng; đồng thời giữ SceneObject và
mesh adapter ban đầu hoạt động.

Tách dữ liệu asset dùng chung khỏi trạng thái từng instance. Chốt thao tác đổi
transform, visibility, material và vòng đời khi instance/root/Level bị hủy.
Renderer tiếp tục nhận dữ liệu trích xuất; không duyệt PlayObject.

**Điều kiện hoàn thành:** cùng một asset được đặt nhiều lần bằng dữ liệu; một
model nhiều phần giữ đúng quan hệ transform/material; thêm hành vi gameplay chỉ
khi cần. Đường tạo/hủy và unload không làm mất hoặc giữ thừa tài nguyên dùng chung.

### Giai đoạn 5 — Import/reimport static model

Đề xuất bắt đầu bằng một tập con glTF 2.0/GLB được công bố rõ. Chưa cam kết FBX,
skeletal mesh, animation hoặc toàn bộ PBR trong đợt đầu.

Importer cần:

- Đọc mesh/primitive/node và tạo asset/composition theo contract đã chọn.
- Quy đổi đơn vị, hệ tọa độ, pivot, winding, normal và UV nhất quán.
- Đọc ảnh và chuyển material/texture sang tập tính năng renderer hỗ trợ.
- Lưu source reference, import settings và mapping AssetId cho các subasset.
- Giữ định danh phù hợp qua reimport; báo phần bị đổi tên/xóa và các xung đột.
- Cập nhật dependency/catalog để dùng lại cook/package/runtime residency hiện có.
- Báo lỗi có ngữ cảnh cho tính năng chưa hỗ trợ; bảo toàn kết quả hợp lệ trước đó
  nếu lần import/reimport mới thất bại.

Importer chạy ở host tool; runtime vẫn đọc cooked content. Import không được
khởi tạo PlayObject hoặc sở hữu GPU resource. Source và metadata có thể được
version-control; cache, mesh/texture dẫn xuất và cooked output ở vùng generated.

**Điều kiện hoàn thành:** người dùng import model của họ rồi đặt vào Level mà
không phải tự chép vertex/pixel sang .jetsrc. Reimport cập nhật nội dung và giữ
các tham chiếu hợp lệ theo chính sách đã công bố.

### Giai đoạn 6 — Workflow project độc lập

Biến Blank3D thành template build/run được. Thiết kế công cụ hoặc lệnh được hỗ
trợ để tạo/kiểm tra project, import, cook, build và package.

Người dùng thêm asset, Level, camera và gameplay type qua cơ chế mở rộng công
khai; không phải sửa Renderer/Launcher hoặc sao chép các quy tắc riêng của
Sandbox. Xác định phần project registration/build catalog còn cần tổng quát hóa.

**Điều kiện hoàn thành:** một project mới dùng engine và cùng content pipeline
mà không cần mượn implementation của project mẫu. Có hướng dẫn chạy lại được
từ source, không phụ thuộc cooked output cũ.

### Giai đoạn 7 — Nghiệm thu workflow bằng project thực

Tạo project mới, import một model có nhiều phần/material trong phạm vi hỗ trợ,
đặt nhiều instance, cấu hình camera, lưu Level rồi cook/package.

Scene kiểm chứng cần quan sát được user-defined component add/remove,
spawn/despawn, cập nhật transform, load/unload Level phụ, resource sharing và
reimport. Phân biệt component/object Ready với
visual thực sự sẵn sàng để render. Scene phải được tạo bằng workflow công khai
đã xây, không thêm đường đặc biệt chỉ để chạy demo.

**Điều kiện hoàn thành:** người dùng khác có thể làm lại các bước với model khác
trong tập tính năng đã công bố. Native tests, visual observation và device
acceptance được ghi nhận riêng theo phạm vi thực tế.

### Giai đoạn 8 — Ánh sáng và hiệu năng trên content thực

Bổ sung material cần thiết và ánh sáng cơ bản, bắt đầu từ ambient/directional
light; xử lý normal đúng khi xoay hoặc scale không đồng nhất.

Sau đó hoàn thiện bounds/frustum culling và đo CPU/GPU frame time, upload,
residency cùng chi phí stream trên workload cụ thể. Quyết định LOD, mipmap,
shadow và thay đổi capacity từ nhu cầu/đo đạc; không tăng giới hạn chỉ để vượt
bài kiểm chứng.

**Điều kiện hoàn thành:** có kết quả hình ảnh và số đo tái lập theo workload,
platform và cấu hình đã nêu; không suy ra FPS hoặc hiệu năng thiết bị thật từ
thời gian chạy validation.

## 5. Ràng buộc khi chuyển thành feature

- Tuân theo [constitution](../../.specify/memory/constitution.md),
  [runtime layers](../Architecture/09-runtime-layers.md) và
  [implementation sequencing](../Architecture/07-implementation-sequencing.md).
- Gameplay/camera policy thuộc Framework/Project; World giữ technical storage;
  RenderCore/Renderer giữ dữ liệu và tài nguyên render; import/cook thuộc host
  tools. SceneFramework giữ semantic documents/codecs.
- Component extensibility là ưu tiên mới. ADR-0027 Accepted thay đúng điều khoản
  defer component L6 của ADR-0008; các điều khoản khác giữ nguyên và implementation
  vẫn phải được kiểm chứng. Không mô tả các ví dụ chưa triển khai như consumer có
  thật. Quy tắc hai implemented consumer cho các shared extraction khác vẫn giữ.
- Giữ đúng Foundation boundary; việc The Forge có sẵn thư viện không tự cấp
  quyền include hoặc dùng nó ở module khác.
- Thay đổi public/foundation cần Android native compilation cùng Windows theo
  quy định hiện hành; kiểm chứng runtime/device là các bước riêng.
- Giữ lịch sử và kết quả Failed/Deferred/Inconclusive; không biến đề xuất hoặc
  compilation thành bằng chứng nghiệm thu.

## 6. Nội dung để bàn tiếp

1. Review lifecycle/cohort, ownership, root và checked-reference API trong ADR-0027.
2. Xác nhận giới hạn/ràng buộc v1: chưa thay root, chưa attachment chéo owner,
   chưa material sections; không nhầm các phần này với khả năng add component.
3. Chọn các user-defined component consumers và oracles cho runtime mutation.
4. Review Level-v3 component codecs, compatibility và migration.
5. Chốt scope material/model/import và project tools sau component foundation.
6. Chọn platform, workload và các bài nghiệm thu trước khi viết spec/tasks.

Physics/collision, character/controller, audio, scripting, editor đồ họa,
animation và các tính năng renderer nâng cao được tách thành các feature sau.
Nếu mục tiêu chuyển sang nhân vật đi lại/tương tác với môi trường, cần đưa
collision/physics vào kế hoạch trước khi coi workflow đó đã hoàn chỉnh.
