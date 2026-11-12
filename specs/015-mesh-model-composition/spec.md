# Feature Specification: Mesh sections, material slots và model composition

**Feature Branch**: `codex/010-architecture-remediation-p1` (giữ nhánh hiện có; chọn feature độc lập theo thư mục)

**Feature Directory**: `specs/015-mesh-model-composition`

**Created**: 2026-11-12

**Status**: Yêu cầu đã làm rõ; kiến trúc mục tiêu được chấp thuận theo ADR-0028 ngày 2026-11-12. Chưa triển khai hoặc nghiệm thu runtime/device.

**Input**: User description: "$speckit-specify hãy lên spec cho phần thực hiện này".
Phạm vi được hiểu từ cuộc trao đổi là giai đoạn 4 của
[workflow roadmap](../../Docs/Plans/engine-user-workflow-roadmap.md):
mesh sections/material slots, overrides từng instance, model nhiều phần dùng lại
được và vòng đời tài nguyên dùng chung sau Feature 014. Việc người dùng yêu cầu
viết spec không được dùng làm bằng chứng chấp thuận kiến trúc.

## Clarifications

### Session 2026-11-12

- Q: Feature 015 cần chạy thành công trên những môi trường nào để được nghiệm thu? → A: Windows và Android trên MuMu là đủ để nghiệm thu Feature 015; kiểm chứng thiết bị ARM64 thật tách sang đợt sau và không chặn đóng feature này.

- Q: Mesh có bắt buộc gán sẵn material mặc định cho mọi slot đang được section sử dụng không? → A: Mọi slot đang được section sử dụng phải có material mặc định hợp lệ trong mesh asset; model/instance vẫn được override.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Hiển thị một mesh có nhiều vùng material (Priority: P1)

Người author tạo một mesh nhà có các nhóm tam giác tường, mái và kính, gán mỗi
nhóm tới material slot tương ứng rồi đặt mesh vào Level. Người dùng nhìn thấy
đủ hình học với đúng material trên từng vùng, qua một mesh component.

**Why this priority**: Đây là khả năng còn thiếu trực tiếp của đường render
whole-mesh/single-material hiện tại và là nền cho model thông thường.

**Independent Test**: Dùng một mesh kiểm chứng với ba section, ba slot và ba
material có màu/texture phân biệt rõ. So sánh vùng hình học đã author với kết
quả hiển thị, không cần model composition hoặc importer.

**Acceptance Scenarios**:

1. **Given** mesh có ba section lần lượt dùng slot wall, roof và glass,
   **When** mesh được chuẩn bị và hiển thị đầy đủ,
   **Then** mọi tam giác được vẽ đúng một lần với material của slot đã gán.
2. **Given** nhiều mảng kính rời nhau cùng thuộc một section,
   **When** đổi material slot glass,
   **Then** tất cả các mảng đó đổi material, các section khác giữ nguyên.
3. **Given** hai section khác nhau cùng trỏ một slot và một slot khác chưa được
   section nào dùng, **When** nạp mesh rồi đổi material của slot dùng chung,
   **Then** cả hai section dùng lựa chọn mới; slot không dùng không tạo hình học
   hoặc nhu cầu resident material chỉ vì có trong danh sách.
4. **Given** một mesh component chứa nhiều section,
   **When** đổi transform của component, **Then** toàn bộ section đi theo cùng
   transform; section không tạo thêm owner, component hay transform riêng.
5. **Given** một material bắt buộc chưa sẵn sàng hoặc thất bại,
   **When** quan sát component, **Then** trạng thái phân biệt chưa sẵn sàng với
   lỗi, không báo hiển thị Ready và không vẽ mesh khuyết section như kết quả hoàn chỉnh.

---

### User Story 2 - Đổi material từng instance mà không sửa asset chung (Priority: P1)

Người author đặt nhiều căn nhà từ cùng mesh, chọn màu tường riêng cho một căn
và khôi phục về mặc định khi cần. Người viết gameplay làm được thao tác tương
đương trong lúc chạy trên instance được phép sử dụng.

**Why this priority**: Dùng lại hình học chỉ hữu ích khi mỗi instance có thể có
diện mạo riêng mà không cần sao chép mesh hoặc sửa các instance khác.

**Independent Test**: Tạo ba instance từ một mesh nhiều slot; đổi/reset một slot
của instance giữa, kiểm tra hai instance còn lại và các slot không được sửa.

**Acceptance Scenarios**:

1. **Given** A, B và C dùng cùng mesh và material mặc định,
   **When** B override slot wall, **Then** chỉ vùng wall của B thay đổi; A, C,
   các slot còn lại và dữ liệu asset chung giữ nguyên.
2. **Given** mesh, model node và instance cùng cung cấp lựa chọn cho một slot,
   **When** giải quyết material, **Then** lựa chọn instance ưu tiên trước model
   node, tiếp theo là mặc định mesh; reset instance trở về lựa chọn model node.
   Đổi thứ tự khai báo slot mà giữ key không làm override chuyển sang vùng khác.
3. **Given** một lựa chọn material đang hợp lệ,
   **When** đổi bằng slot không tồn tại, asset sai loại/ngoài catalog hợp lệ,
   giá trị không hợp lệ hoặc thao tác không thể được nhận vì hết dung lượng,
   **Then** thao tác bị từ chối, lựa chọn trước đó giữ nguyên và có lý do cụ thể.
4. **Given** nhiều lựa chọn mới hợp lệ đã được nhận trong lúc chạy,
   **When** quá trình tải chưa xong, **Then** trạng thái chưa sẵn sàng được báo
   rõ; chỉ hiển thị component khi toàn bộ section bắt buộc của lựa chọn hiện tại
   sẵn sàng, không âm thầm dùng material khác hoặc chỉ vẽ phần đã tải.
5. **Given** instance đã hết quyền sử dụng hoặc đang kết thúc,
   **When** yêu cầu đổi/reset material qua tham chiếu cũ,
   **Then** yêu cầu bị từ chối và không tác động instance mới hoặc instance khác.

---

### User Story 3 - Dùng chung mesh và thu hồi đúng khi instance kết thúc (Priority: P1)

Người dùng đặt nhiều căn nhà từ cùng asset trong một hoặc nhiều Level, hủy từng
căn rồi unload Level. Người dùng hiểu được tài nguyên nào dùng chung và vì sao
bộ nhớ có thể còn được giữ sau khi instance cuối kết thúc.

**Why this priority**: Chia sẻ tài nguyên và cleanup an toàn là điều kiện để
spawn/despawn hoặc streaming không làm nhân bản hình học hay giải phóng sớm.

**Independent Test**: Dùng mesh/material hợp lệ hiện có cũng đủ để kiểm tra:
tạo nhiều instance trong hai Level, hủy/unload theo thứ tự và quan sát tài
nguyên dùng chung, cache, công việc còn giữ và kết quả thu hồi cuối.

**Acceptance Scenarios**:

1. **Given** một mesh với cùng identity/nội dung đang resident trên cùng thiết
   bị, **When** thêm các instance dùng mesh đó, **Then** các instance chia sẻ
   hình học đã nạp; trạng thái transform/visibility/material riêng không tạo
   thêm bản hình học cho mỗi instance.
2. **Given** A và B ở hai Level cùng dùng một mesh,
   **When** hủy A hoặc unload Level của A, **Then** B tiếp tục hiển thị và giữ
   identity, transform, lựa chọn material; tài nguyên B còn cần không bị thu hồi.
3. **Given** không còn instance hiển thị mesh nhưng Level/preload vẫn giữ nhu
   cầu dữ liệu hoặc cache còn giữ nội dung, **When** kiểm tra tài nguyên,
   **Then** hệ thống báo được lý do giữ; số PlayObject bằng không không tự
   được báo là bộ nhớ đã giải phóng.
4. **Given** instance cuối đã kết thúc nhưng frame đã chuẩn bị/gửi vẫn dùng tài
   nguyên, **When** yêu cầu thu hồi, **Then** tài nguyên còn được giữ tới khi
   mọi công việc liên quan kết thúc; không giải phóng sớm để làm số đếm về zero.
5. **Given** mọi nhu cầu/pin đã được nhả, công việc liên quan đã được xác nhận
   hoàn tất và cache không dùng đã được trim, **When** việc thu hồi ổn định,
   **Then** tài nguyên riêng của tập kiểm chứng trở về baseline đã ghi.
6. **Given** nội dung đã được thu hồi hợp lệ hoặc thiết bị đã được tạo lại,
   **When** tạo instance sau đó, **Then** nội dung được nạp/upload lại khi cần
   và tham chiếu instance cũ không hợp lệ trở lại.

---

### User Story 4 - Author một model nhiều phần và đặt nhiều lần (Priority: P2)

Người author lưu một định nghĩa model gồm các node có quan hệ cha/con, mesh,
transform và lựa chọn material mặc định. Khi đặt model vào Level, người dùng
tham chiếu định nghĩa đó thay vì chép lại cả cây hoặc viết class gameplay riêng
cho từng loại model.

**Why this priority**: Model nhiều bộ phận là đầu vào cần thiết trước importer;
cấu trúc component đã có phải trở thành workflow nội dung dùng lại được.

**Independent Test**: Dùng các mesh một material đã có để author model gồm
shell, door_pivot, door và porch; door là con của door_pivot. Đặt hai instance,
đổi vị trí cả model và xoay cửa một instance, không cần hỗ trợ material nâng cao.

**Acceptance Scenarios**:

1. **Given** một định nghĩa model có bốn node nêu trên,
   **When** đặt nhiều lần bằng dữ liệu Level,
   **Then** mỗi instance có cây bộ phận và trạng thái riêng, dùng chung asset
   hình học; không yêu cầu một loại PlayObject mới cho mỗi mesh/model.
2. **Given** hai instance cùng model,
   **When** di chuyển root của A hoặc đổi transform/visibility của một phần A,
   **Then** đúng nhánh A bị tác động; B và nhánh độc lập giữ nguyên.
3. **Given** một phần cần xoay quanh pivot,
   **When** xoay node pivot, **Then** phần con đi theo đúng quan hệ transform;
   thao tác này dùng bộ phận có transform, không dùng section như khớp chuyển động.
4. **Given** model vị trí/mesh đã chuẩn bị và component hành vi đã đăng ký,
   **When** tạo từ Level với behavior khai báo trong tập ban đầu, hoặc tạo model
   runtime rồi gắn behavior qua owner Ready trong một callback hợp lệ,
   **Then** mỗi đường dùng đúng admission/cohort/lifecycle hiện có: behavior
   của Level tham gia tập ban đầu, behavior thêm runtime bắt đầu ở lượt đủ
   điều kiện sau; owner không Prepare/Start lại và không có dispatcher thứ hai.
5. **Given** dữ liệu có key trùng, parent mất, cycle, transform sai hoặc tổng
   expansion vượt giới hạn, **When** preflight/admission,
   **Then** không tạo hoặc công bố một instance thiếu bộ phận; instance đang
   sống không bị sửa để nhường dung lượng.
6. **Given** đang có frame giữ tài nguyên của model,
   **When** hủy instance hoặc unload Level,
   **Then** mọi bộ phận và component hành vi thuộc instance được kết thúc
   đúng ownership, trong khi tài nguyên dùng chung còn người sử dụng vẫn tồn tại.

---

### User Story 5 - Cook, kiểm tra và dùng lại nội dung cũ an toàn (Priority: P2)

Người author tạo source cho mesh sections và model, kiểm tra rồi cook/package
bằng workflow host được hỗ trợ. Nội dung sai có thông báo tới đúng mesh,
section, slot hoặc node; lần cook lỗi không phá package hợp lệ trước đó.

**Why this priority**: Khả năng sử dụng engine cần được cung cấp qua nội dung
và công cụ công khai, với compatibility có thể dự đoán.

**Independent Test**: Cook một bộ nội dung mới và bộ single-material cũ, làm
sai từng trường hợp dữ liệu, kiểm tra package/identity trước và sau thất bại.

**Acceptance Scenarios**:

1. **Given** source hợp lệ và toàn bộ dependency,
   **When** check/cook/package rồi chạy, **Then** material mapping, hierarchy
   và overrides đúng; runtime không cần đọc file authoring.
2. **Given** range section sai, slot trùng/không tồn tại, material sai loại,
   slot đang dùng thiếu mặc định trong mesh dù model/instance đã gán override,
   hoặc dependency thiếu/sai, **When** kiểm tra dữ liệu,
   **Then** lỗi được phát hiện trước công bố nội dung hoặc construction
   gameplay tương ứng, kèm vị trí dữ liệu gây lỗi.
3. **Given** một lần cook thành công,
   **When** cook lại với đầu vào và lựa chọn không đổi,
   **Then** bytes, identity, content keys và membership không đổi;
   khi cook thất bại thì package thành công trước đó được giữ nguyên.
4. **Given** nội dung whole-mesh/single-material, Level-v1/v2/v3 và các
   composition cũ đang được hỗ trợ,
   **When** dùng cùng đầu vào cũ, **Then** hành vi cũ và bytes/keys của đầu
   vào không thay đổi được giữ; việc load/cook không tự migrate source.
5. **Given** phiên bản dữ liệu mới không được hỗ trợ hoặc source cần nâng cấp,
   **When** đọc/kiểm tra, **Then** báo lỗi phiên bản rõ ràng; mọi migration
   được cung cấp đều tường minh, giữ identity và có bảo vệ authored edits.

---

### User Story 6 - Người khác làm lại workflow trong hai project độc lập (Priority: P2)

Người dùng engine làm theo hướng dẫn để author một model khác, đặt nhiều
instance, đổi material và kiểm chứng cleanup mà không sửa implementation của
engine hoặc dùng đường đặc biệt dành cho demo.

**Why this priority**: Hai consumer thực chứng minh workflow dùng chung phù hợp
với người dùng engine, thay vì chỉ chạy được trong một scene hardcode.

**Independent Test**: Sandbox và ContentValidation author model/content khác
nhau qua cùng workflow, tự cook và chạy; một người khác làm lại bằng hướng dẫn.

**Acceptance Scenarios**:

1. **Given** hai project với nội dung riêng,
   **When** mỗi project author/cook/đặt model nhiều phần,
   **Then** cả hai dùng cùng cơ chế công khai và không cần sửa Renderer,
   Launcher hoặc danh sách loại engine cho từng model.
2. **Given** hướng dẫn và đầu vào authored, không có cooked cache cũ,
   **When** người dùng làm lại trên mỗi môi trường nghiệm thu,
   **Then** tạo được kết quả đúng và truy được lỗi section/slot/node theo hướng dẫn.
3. **Given** cùng workload tạo/hủy, đổi material, hide/show và stream Level,
   **When** chạy lặp lại và reload surface,
   **Then** survivor không đổi identity/trạng thái, dữ liệu không tích lũy
   theo số vòng và kết quả từng platform được báo đúng phạm vi quan sát.

### Edge Cases

- Section rỗng, nhóm tam giác vượt mesh, không đủ bộ ba chỉ số, range chồng lấn
  hoặc bỏ sót tam giác; phép tính count/size tràn; chỉ số đỉnh ngoài giới hạn.
- Nhiều vùng rời nhau trong một section, nhiều section cùng slot, slot chưa dùng
  được phép chưa gán material; slot trùng tên, slot lạ hoặc slot đang dùng thiếu
  mặc định trong mesh dù model/instance có override phải bị từ chối.
- Một material dùng cho nhiều slot/model; đổi material tạo dependency texture mới;
  nạp lỗi, tài nguyên chưa resident, phiên bản không hỗ trợ hoặc thiết bị đổi epoch.
- Đổi/reset slot lặp lại; đổi khi hidden, đang tải hoặc đang Ending;
  tham chiếu từ owner/Level/phiên cũ và thao tác không có quyền.
- Node/model keys trùng với thành viên owner khác, parent lạ, cycle, root sai,
  transform không hợp lệ; nguồn model lồng nhau không thuộc phạm vi v1.
- Thêm instance đủ để chạm giới hạn component, section, slot, dữ liệu chuẩn bị,
  yêu cầu tải hoặc tài nguyên; giới hạn bằng đúng mức và vượt một đơn vị.
- Không còn instance nhưng còn preload/demand, cache, frame đang giữ hoặc GPU chưa
  xong; yêu cầu trim khi tài nguyên vẫn được dùng; hủy lúc preparation chưa xong.
- Unload một Level còn Level khác dùng chung; hủy toàn bộ instance rồi tạo lại;
  surface reload và shutdown trong lúc có công việc giữ tài nguyên.
- Metadata source/cooked bị hỏng hoặc không khớp dependency; cook/migration bị ngắt;
  lần chạy kiểm chứng mất log hoặc không chứng minh được GPU đã hoàn tất.

## Requirements *(mandatory)*

### Scope and Governance

Phạm vi v1 gồm mesh tĩnh nhiều section/material slot, default và override theo
instance, định nghĩa model không lồng nhau bằng cây bộ phận, Level authoring,
tạo/hủy instance lúc chạy với cấu hình đã chuẩn bị, cook/package, compatibility
và kiểm chứng chia sẻ/thu hồi tài nguyên. Mỗi model instance v1 có một PlayObject
owner; mọi node được tạo thuộc owner và Level đó. Người dùng có thể gắn thêm
component hành vi do project sở hữu theo cơ chế hiện có.

Ngoài phạm vi: importer/reimporter glTF/GLB/FBX, model recipe lồng nhau,
prefab inheritance/variants hoặc hot replacement toàn bộ model đang sống,
root replacement, attachment chéo owner, editor đồ họa, skeletal animation,
physics/collision mới, save game/networking, scripting, World:Object stage 3,
PBR/lighting mới, transparency/refraction, shader graph, LOD/culling mới và cam
kết tự gộp draw calls. Tên slot glass trong bài nhà chỉ dùng material
màu/texture hiện hỗ trợ để nhận biết vùng hình học.

[Constitution 4.0.0](../../.specify/memory/constitution.md),
[runtime layers](../../Docs/Architecture/09-runtime-layers.md),
[module map](../../Docs/Architecture/02-module-map.md) và
[dependency rules](../../Docs/Architecture/03-dependency-rules.md) chi phối spec.
Contracts nền là [components](../../Docs/Architecture/Contracts/components.md),
[rendering](../../Docs/Architecture/Contracts/rendering.md),
[assets/resources](../../Docs/Architecture/Contracts/assets-and-resources.md),
[cooked content](../../Docs/Architecture/Contracts/cooked-content.md) và
[Level management](../../Docs/Architecture/Contracts/level-management.md).

- **Constitution I/III**: Giữ hướng Project -> Framework -> Engine và trách nhiệm
  hiện tại; Core không nhận semantics model, material hoặc gameplay.
- **Constitution II**: Giữ nguyên các boundary The Forge và exact math gateway;
  yêu cầu này không mở rộng quyền include hay đưa native types vào public contracts.
- **Constitution IV**: [ADR-0028](../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md)
  đã được chấp thuận ngày 2026-11-12 cho các phạm vi owner được liệt kê. Nó chỉ
  thay các điều khoản được nêu rõ của ADR-0016/0022/0025/0026/0027; mọi điều khoản
  còn lại giữ hiệu lực và lịch sử cũ không bị sửa. Tài liệu target được đồng bộ
  riêng với hành vi source hiện có; implementation và bằng chứng vẫn là các gate sau.
- **Constitution V**: Model/instance/assets có ownership và lifetime riêng;
  giữ checked access, lifecycle và frame/resource retirement đang được hỗ trợ.
- **Constitution VI/VII**: Cần kiểm chứng tương xứng và hướng dẫn authored cùng
  implementation; output/cache/cooked data vẫn generated và ignored. Viết spec
  hoặc hoàn tất checklist yêu cầu không chứng minh runtime/device acceptance.
- Quy tắc [hai implemented consumer](../../Docs/Architecture/07-implementation-sequencing.md)
  vẫn áp dụng cho shared extraction. Sandbox và ContentValidation là consumer
  cần triển khai/kiểm chứng của feature mới, chưa phải bằng chứng đã hoàn thành.

Chi tiết wire layout, cơ chế dựng model và việc phân bổ responsibility cụ thể
cho phần mới được quyết định trong ADR/plan. Asset giữ technical bytes/residency;
Framework giữ model/component semantics, host tools giữ authoring/cook; Renderer
tiếp tục chỉ nhận dữ liệu render trích xuất, không duyệt model/gameplay graph.

### Functional Requirements

- **FR-001**: Người author MUST khai báo được mesh tĩnh gồm nhiều section và danh
  sách material slot có key ổn định; mỗi section chọn đúng một slot.
- **FR-002**: Các section MUST phân hoạch toàn bộ tam giác cần vẽ của mesh:
  không section rỗng, range chồng lấn, bỏ sót, vượt hình học hoặc số liệu tràn;
  nhóm hình học không bắt buộc liền nhau về không gian.
- **FR-003**: Với mesh định dạng mới có metadata section/slot, nhiều section
  MUST được phép dùng cùng một slot; slot chưa dùng
  được phép tồn tại và có thể chưa gán material, nhưng không tạo thêm hình học
  hoặc bắt buộc residency material chỉ vì được khai báo. Slot key trùng/lạ hoặc
  slot đang dùng thiếu material mặc định hợp lệ trong mesh MUST bị từ chối có
  ngữ cảnh, kể cả khi model/instance dự định override slot đó.
- **FR-004**: Mỗi section MUST được vẽ bằng material đã giải quyết cho slot của
  nó, không thiếu/lặp hình học hoặc tự dùng một material cho toàn mesh.
- **FR-005**: Section MUST không tự tạo owner/component/transform riêng; mọi
  section của một mesh component dùng transform chung. Bộ phận cần transform
  độc lập phải biểu diễn được bằng node/component riêng.
- **FR-006**: Mesh định dạng mới có metadata section/slot MUST có material
  mặc định hợp lệ cho mọi slot đang được section sử dụng; model node và
  instance có thể override. Thứ tự giải quyết
  MUST là instance, model node, mesh default; kết quả được xác định theo key,
  không đổi nghĩa do đổi thứ tự slot. Reset về mesh default không tạo ra slot
  đang dùng nhưng chưa được gán material.
- **FR-007**: Người dùng MUST đặt, đổi, truy vấn và xóa override từng slot
  trên từng mesh component khi author và khi chạy; xóa override khôi phục mức
  mặc định kế tiếp, không ghi sửa asset chung.
- **FR-008**: Đổi material/transform/visibility của một instance MUST không đổi
  instance khác hoặc các slot/nhánh không được nhắm tới.
- **FR-009**: Thao tác chọn/reset material không hợp lệ hoặc không thể admission
  MUST bị từ chối không đổi lựa chọn hợp lệ trước đó. Chọn asset hợp lệ đã được
  nhận nhưng chưa tải xong MUST được quan sát là chưa sẵn sàng. Sau khi lựa
  chọn được nhận, lỗi tải MUST được báo cho lựa chọn đó; không tự fallback về
  lựa chọn cũ.
- **FR-010**: Mesh component MUST phân biệt gameplay Ready, nội dung đang tải,
  nội dung lỗi và hiển thị Ready. V1 chỉ đưa component vào hiển thị khi toàn bộ
  section/material bắt buộc của lựa chọn hiện tại sẵn sàng; các component độc lập
  đã sẵn sàng vẫn có thể hiển thị.
- **FR-011**: Override và truy vấn runtime MUST tuân theo identity/generation,
  owner/Level, quyền callback và thread affinity hiện có; tham chiếu hết hạn
  không kéo dài lifetime, sửa instance mới hoặc mở rộng quyền qua owner.
- **FR-012**: Người author MUST lưu và tham chiếu được một định nghĩa model
  dùng lại, chứa node keys, quan hệ cha/con, local transform, mesh references,
  local visibility và material defaults theo node, không cần class gameplay
  riêng cho từng model hay chép toàn bộ graph ở mỗi vị trí đặt.
- **FR-013**: Mỗi instance model v1 MUST có đúng một PlayObject owner và dùng
  root được hỗ trợ của owner; mọi node/component thuộc cùng owner/Level. Instance
  không sở hữu asset bytes và attachment không chuyển ownership.
- **FR-014**: Model MUST biểu diễn được node có transform không có mesh và node
  mesh, gồm pivot với con; thay đổi transform root/nhánh và visibility MUST giữ
  quan hệ cha/con và cờ cục bộ theo contract hiện tại.
- **FR-015**: Node keys MUST duy nhất trong tập component sau composition;
  parent mất/sai loại, cycle, key dành riêng hoặc xung đột với thành viên owner
  MUST được phát hiện trước admission/construction tương ứng, không override ngầm.
- **FR-016**: Instance từ Level và từ thao tác tạo runtime được hỗ trợ với
  cấu hình đã chuẩn bị MUST dùng cùng quy tắc component admission, dispatch,
  quyền truy cập và cleanup; model không thêm vòng lặp lifecycle hoặc World riêng.
  Đường tạo model runtime v1 dựng graph vị trí/mesh đã chuẩn bị, không sao chép component
  hành vi/camera bổ sung chỉ được khai báo trên object trong Level. Caller phải
  đợi owner Ready rồi dùng API thêm component hiện có; thành viên mới tham gia
  cohort sau, không làm owner Prepare/Start lại. Các thành viên khai báo trong
  Level vẫn đi qua tập khởi tạo ban đầu theo contract hiện có.
- **FR-017**: Người dùng MUST tìm/quan sát được các bộ phận của instance qua
  key/tham chiếu có kiểm tra để điều khiển transform, visibility và material;
  người viết project có thể thêm hành vi qua component đã đăng ký hiện có.
- **FR-018**: Cùng mesh identity và cùng phiên bản nội dung, trên cùng thiết bị,
  MUST chia sẻ hình học resident giữa các component/instance/Level; đổi material
  riêng không nhân bản vertex/index data của mesh.
- **FR-019**: Nhu cầu tải trùng đối với cùng nội dung MUST dùng lại công việc/
  dữ liệu đang được giữ hợp lệ. Cam kết chia sẻ không phải cam kết nạp đúng một
  lần cho toàn bộ phiên; thu hồi hợp lệ hoặc device reset có thể cần nạp lại.
- **FR-020**: Hủy component/owner hoặc unload Level MUST nhả nhu cầu thuộc phạm vi
  đó theo cleanup hiện có; survivor không mất tài nguyên, identity hoặc state.
  Việc kết thúc logic không được giải phóng bộ nhớ còn người sử dụng.
- **FR-021**: Khi không còn instance, hệ thống MUST vẫn giữ dữ liệu mà Level/
  preload, cache hoặc công việc đang chuẩn bị/render còn cần, đồng thời phân biệt
  được lý do giữ với tài nguyên đã đủ điều kiện thu hồi.
- **FR-022**: Chỉ khi không còn nhu cầu/pin hợp lệ và công việc liên quan đã
  được xác nhận hoàn tất, tài nguyên không dùng MUST đủ điều kiện thu hồi qua
  cơ chế trim/retirement hiện có. Sau drain/trim ổn định, tài nguyên riêng của
  workload MUST trở lại baseline; file authored/cooked không bị xóa vì destroy.
- **FR-023**: Hủy trong lúc chuẩn bị, lỗi tải, lỗi component hoặc shutdown MUST
  dọn phần đã nhận theo các điều kiện an toàn hiện có; lỗi chưa dọn an toàn
  MUST giữ ownership/charges và không báo đã cleanup thành công.
- **FR-024**: Surface reload MUST giữ identity và trạng thái gameplay/overrides
  của survivor; thay Level/World/phiên phải vô hiệu đúng tham chiếu cũ.
- **FR-025**: Host workflow MUST author/check/cook/package được section/slot,
  model và instance declarations mới; runtime chỉ dùng dữ liệu cooked đã được
  kiểm tra, không import hoặc parse source trong khi chơi.
- **FR-026**: Dependency closure MUST bao gồm các mesh và material/texture có
  thể được lựa chọn bởi model/instance đã đóng gói. Package membership và nhu
  cầu resident MUST được phân biệt; asset có trong package không tự là asset
  bắt buộc thường trú và khai báo slot chưa dùng không tự tạo nhu cầu hiển thị.
  Người author MUST đưa được material chỉ dự định chọn lúc chạy vào package
  có kiểm tra; lựa chọn runtime ngoài catalog hợp lệ MUST bị từ chối có ngữ cảnh.
- **FR-027**: Source/cooked document, graph, cấu hình, identity/kind/dependency
  và geometry/section/slot metadata cần cho admission của đường model/sectioned
  mới MUST được kiểm tra
  trước constructor gameplay tương ứng; thiếu metadata này phải giữ Preparing,
  không được coi là đã preflight. Mọi payload cooked MUST được kiểm tra lại
  version/bounds/digest và nội dung khi đọc, trước khi công bố payload hoặc upload/
  dùng dữ liệu đó; không tin bytes chỉ vì host đã kiểm tra source. Material/
  texture chỉ được yêu cầu sau có thể báo lỗi tải/integrity sau khi owner tồn tại;
  lựa chọn hiện tại chuyển Failed, không báo hiển thị Ready hoặc giải phóng sớm.
- **FR-028**: Lỗi MUST xác định được mesh/model/instance và section/slot/node
  hoặc trường nguồn liên quan, phân biệt dữ liệu sai, không hỗ trợ, thiếu dung
  lượng, lỗi tải, chưa sẵn sàng và lỗi cleanup; diagnostics phải có giới hạn.
- **FR-029**: Cùng đầu vào/lựa chọn cook MUST cho kết quả bytes/keys/membership
  ổn định; cook lỗi không thay package thành công trước đó. Các đầu vào không
  thay đổi vẫn giữ identity và kết quả tương thích đã công bố.
- **FR-030**: Format/public contract mới MUST có version và chính sách tương
  thích được review qua ADR; dữ liệu single-material cũ, Level-v1/v2/v3 và các
  composition đang hỗ trợ MUST giữ nghĩa/bytes/keys khi đầu vào cũ không đổi.
  Load/cook không tự ghi lại hoặc migrate source.
- **FR-031**: Mọi migration được cung cấp MUST tường minh, giữ authored identity,
  phát hiện source thay đổi và bảo vệ kết quả hợp lệ trước đó; phiên bản chưa
  hỗ trợ MUST bị từ chối, không đoán layout hay tự chuyển nghĩa.
- **FR-032**: Legacy root visual và mesh adapter cũ MUST giữ behavior trên đầu
  vào cũ; thao tác legacy chỉ tác động lane của nó, không ghi đè material của
  component con, render trùng hoặc tự áp một material lên mesh nhiều slot mới.
  Mesh cũ không có metadata slot MUST tiếp tục dùng cặp mesh/material tường minh.
  Binding tương thích key material của model dùng mesh cũ không phải slot được
  author trong mesh asset và không yêu cầu sửa bytes cũ; FR-003/FR-006 vẫn cấm
  default thiếu trên mọi slot đang dùng của mesh định dạng mới. Component thuộc
  đường model mới hoặc mesh có metadata section/slot giữ layout/baseline cố định;
  thay hoặc xóa lựa chọn toàn bộ mesh không thuộc thao tác v1 trên đường này,
  người dùng ẩn/hiện hoặc gỡ component theo lifecycle. Trạng thái render rỗng
  khi ẩn/đóng không phải slot thiếu material mặc định.
- **FR-033**: Hệ thống MUST công bố giới hạn hữu hạn cho sections, slots, nodes,
  overrides và tổng expansion, tính chúng trong các budget aggregate hiện tại.
  Chạm/vượt giới hạn phải có kết quả xác định trước allocation/construction/
  publication tương ứng; không bỏ bớt section/node hoặc nhân pool theo instance.
- **FR-034**: Mọi yêu cầu vượt giới hạn MUST thất bại không làm hỏng survivor,
  không wrap counters và không nâng các giới hạn hiện hành chỉ để vượt bài thử.
  Kích thước cụ thể của các bảng mới là đầu ra ADR/plan phải được kiểm chứng
  trước implementation, không phải cam kết dung lượng chưa được đo của spec.
- **FR-035**: Cả Sandbox và ContentValidation MUST triển khai consumer thực với
  model/content riêng qua cùng workflow công khai, không thêm nhánh render,
  factory/type switch hoặc nguồn dữ liệu riêng chỉ cho demo.
- **FR-036**: Hành vi được công bố MUST nhất quán trên Windows và Android với
  các configuration/composition hiện hỗ trợ. Windows và Android trên MuMu là
  đủ để nghiệm thu Feature 015; kiểm chứng thiết bị ARM64 thật tách sang đợt
  sau và không chặn đóng feature này. Build, native execution, quan sát hình ảnh
  và lifecycle/resource evidence MUST được ghi riêng theo selection thực tế;
  kết quả MuMu không được chuyển thành nghiệm thu physical ARM64.
- **FR-037**: Hướng dẫn MUST giải thích section so với slot và component, precedence
  override, author/cook/đặt model, tạo/hủy, preload/cache/trim và lý do tài nguyên
  chưa release; người khác làm lại được từ authored inputs với cache sạch.
- **FR-038**: Tất cả thay đổi MUST giữ hướng dependency, ownership và boundary
  nền được nêu trong Scope and Governance; Renderer chỉ nhận dữ liệu trích xuất,
  public contracts không lộ native backend types, generated outputs vẫn ignored.

### Key Entities *(include if feature involves data)*

- **Mesh asset**: Hình học tĩnh dùng chung có identity/nội dung độc lập với các
  instance; chứa sections, slot keys và lựa chọn material mặc định.
- **Mesh section**: Nhóm tam giác trong một mesh được vẽ bằng một slot; không
  có transform hoặc gameplay lifecycle riêng.
- **Material slot**: Điểm gán material có key ổn định trong mesh; có thể được
  không, một hoặc nhiều section tham chiếu. Slot đang được tham chiếu luôn có
  material mặc định hợp lệ trong mesh; slot chưa dùng có thể chưa gán material.
  Đây là slot được author trong mesh định dạng mới, khác binding tương thích
  một material do model cung cấp cho mesh cũ không có metadata slot.
- **Material selection/override**: Lựa chọn asset material ở mức mesh default,
  model node hoặc instance, có precedence và thao tác reset rõ ràng.
- **Model definition**: Nội dung dùng lại mô tả cây bộ phận không lồng recipe,
  mesh references, placement và defaults; không chứa trạng thái của instance.
- **Model node**: Bộ phận có key, parent và transform; có thể mang mesh hoặc
  chỉ làm pivot, được dựng thành thành viên thuộc owner của instance.
- **Model instance**: Một lần đặt/tạo model, gắn với một PlayObject/Level,
  có component identities, transform, visibility, overrides và hành vi riêng.
- **Resource demand/retention observation**: Yêu cầu hoặc công việc giữ dữ liệu
  resident, tách biệt với asset identity và số instance; phản ánh nhu cầu Level/
  preload, cache, frame đang giữ và công việc chưa hoàn tất.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Một mesh kiểm chứng có ít nhất ba section và ba slot hiển thị
  đúng 100% vùng đã author, không thiếu/lặp tam giác; bài riêng chứng minh hai
  section dùng chung một slot và nhiều vùng rời nhau trong một section.
- **SC-002**: Với 12 instance cùng model chia đều vào hai Level, đổi/reset một
  slot và một nhánh trên một instance cho đúng kết quả; 11 instance còn lại và
  các slot/nhánh không bị nhắm tới giữ nguyên trong toàn bộ bài quan sát.
- **SC-003**: Tăng từ một lên 12 instance cùng nội dung không tạo thêm bản hình
  học resident cho từng instance; unload một Level vẫn giữ sáu survivor hiển
  thị đúng. Đối chiếu tài nguyên dùng chung tách biệt với chi phí state instance.
- **SC-004**: Sau 100 vòng tạo/hủy, đổi/reset material, hide/show và load/unload
  tuần tự trong giới hạn đã công bố, mỗi điểm cuối đã drain/trim có số tài
  nguyên riêng không còn dùng và lượng giữ tương ứng bằng baseline ban đầu.
  Baseline MUST được ghi trước vòng đầu, cố định survivor/phạm vi và các nhóm
  tài nguyên giữ có chủ đích; mỗi điểm so sánh phải về cùng trạng thái đó.
  Không được thêm loại trừ sau khi thấy số đo tăng; mọi chênh lệch hoặc hold
  chưa giải thích vẫn là lỗi hoặc quan sát chưa đủ kết luận.
- **SC-005**: Một định nghĩa model có ít nhất bốn node authored, gồm pivot và
  con, được đặt ít nhất ba lần bằng tham chiếu; từng instance có transform/
  material riêng và không yêu cầu một class gameplay mới cho loại model đó.
- **SC-006**: 100% trường hợp dữ liệu lỗi hoặc vượt giới hạn trong các nhóm
  Edge Cases bị từ chối ở boundary tương ứng, có ngữ cảnh định vị: cấu hình/
  graph/metadata cần cho admission đường mới và expansion sai tạo zero
  constructor tương ứng; payload
  tải sau bị chặn trước công bố/upload và được báo Failed cho lựa chọn đã nhận.
  Các trường hợp hợp lệ đúng giới hạn được nhận khi còn đủ các budget aggregate
  khác; lỗi cook không thay package hợp lệ trước đó.
- **SC-007**: Toàn bộ fixture compatibility có đầu vào cũ không đổi giữ kết
  quả cũ; hai lần cook sạch với cùng inputs/lựa chọn có bytes/keys/membership
  giống nhau, không tự sửa source.
- **SC-008**: Sandbox và ContentValidation hoàn thành workflow với nội dung
  riêng từ cache sạch trên Windows và Android trên MuMu; hướng dẫn cho phép
  một người dùng khác author model thay thế bằng các khả năng đã công bố.
  Kiểm chứng thiết bị ARM64 thật không là điều kiện đóng Feature 015.
- **SC-009**: Mọi lần hủy/unload, giữ frame và reload surface trong tập nghiệm
  thu không giải phóng tài nguyên đang dùng, không phục hồi tham chiếu cũ hoặc
  làm đổi state survivor; kết quả an toàn phải có quan sát tương ứng, không suy
  từ thời gian chờ hay việc ứng dụng chưa crash.

### Requirement Coverage

Các ánh xạ dưới là mục tiêu kiểm chứng để lập plan/tasks, chưa phải kết quả Passed.

| Yêu cầu | Hành trình/oracle chính | Kết quả |
| --- | --- | --- |
| FR-001–FR-005 | Story 1; geometry mapping, shared/unused slot, transform | SC-001, SC-006 |
| FR-006–FR-011 | Story 2; precedence/reset, failure và quyền truy cập | SC-002, SC-006, SC-009 |
| FR-012–FR-017 | Story 4; repeated definition, graph, admission/lifecycle | SC-005, SC-006, SC-009 |
| FR-018–FR-024 | Story 3 và Story 4.6; sharing, holders, drain/trim, surface | SC-003, SC-004, SC-009 |
| FR-025–FR-032 | Story 5; validation, dependencies, deterministic cook/compatibility | SC-006, SC-007 |
| FR-033–FR-034 | Story 4.5, Story 5.2 và Edge Cases; boundary/rejection | SC-004, SC-006 |
| FR-035–FR-037 | Story 6; independent projects, repeated public workflow | SC-008, SC-009 |
| FR-038 | Scope and Governance; boundary review và checks tương ứng | SC-007, SC-008 |

## Assumptions

- Phạm vi tham chiếu là toàn bộ giai đoạn 4, gồm cả model composition; giai
  đoạn import/reimport và project tools tiếp tục được tách riêng.
- Nội dung ban đầu được author bằng dữ liệu/công cụ host hiện có được mở rộng.
  Không cần importer hoặc editor đồ họa để chứng minh feature này.
- Model v1 là cây node vị trí/mesh thuộc một owner cho mỗi instance, có thể kèm
  behavior của project. Recipe lồng nhau, kế thừa model và hot replacement
  toàn graph chưa thuộc phạm vi. Đây là target đã được chấp thuận trong
  ADR-0028; không phải tuyên bố implementation đã hoàn thành.
- Material dùng tập unlit màu/texture hiện hỗ trợ. Mục tiêu là mapping đúng;
  slot kính không cam kết transparency, phản xạ, khúc xạ hoặc PBR mới.
- Định nghĩa model/mesh đã được chuẩn bị hoặc nạp qua workflow cooked trước
  khi thao tác tạo runtime có thể thành công. Đọc source và import lúc chơi
  không thuộc đường này; trạng thái đang tải/lỗi vẫn phải quan sát được.
- Visibility không là lệnh unload. Hiding giữ lựa chọn để show lại đúng; thao
  tác trim không thu hồi tài nguyên còn nhu cầu/pin hợp lệ.
- Chia sẻ mesh đã có là baseline phải giữ/mở rộng cho sections/model; feature
  không xây cơ chế GC hay shared ownership kiểu UObject, không hứa nạp asset
  đúng một lần xuyên suốt mọi eviction hoặc device reset.
- Dùng [resource profile hiện hành](../../Docs/Validation/resource-budgets.md)
  và các giới hạn component/Level hiện có. Workload 12 instance/100 vòng là
  bài nghiệm thu trong budget, không phải giới hạn hỗ trợ tối đa hay cam kết FPS.
- Phạm vi nghiệm thu Windows và Android trên MuMu của Feature 015 đã được
  chốt trong Session 2026-11-12; không kế thừa phê duyệt/Passed của Feature 014.
  Thiết bị ARM64 thật được kiểm chứng riêng sau, không chặn đóng feature này.
  OS-native TERM/INIT, thermal/battery, race-free và performance vẫn cần bằng
  chứng riêng; chúng không được tự nhận đã nghiệm thu.
- Feature 014 và contracts đang duy trì cung cấp nền component/Level/lifecycle.
  ADR-0028 đã chấp thuận phần ownership/format/limits mới; hai consumer thực,
  accounting, implementation và kiểm chứng vẫn cần hoàn thành theo tasks.
  Hồ sơ chấp thuận không biến chúng thành kết quả đã có.
