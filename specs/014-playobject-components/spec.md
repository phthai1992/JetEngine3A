# Feature Specification: Extensible PlayObject Components

**Feature Branch**: codex/010-architecture-remediation-p1 (nhánh hiện có được giữ nguyên; feature được chọn độc lập qua thư mục bên dưới)

**Feature Directory**: specs/014-playobject-components

**Created**: 2026-11-07

**Status**: ?? tri?n khai v? nghi?m thu trong ph?m vi Windows + MuMu ng?y 2026-11-08; xem [closure](closure.md). Thi?t b? ARM64 th?t thu?c ??t ki?m ch?ng sau.

**Input**: User description: "Xây hệ thống component như Unreal để người dùng engine có thể viết loại component của mình, lắp ghép và thêm/gỡ động vào PlayObject; component thuộc tầng gameplay. Lên spec để thực hiện hệ thống đã thảo luận."

## Clarifications

### Session 2026-11-07

- Q: Đợt nghiệm thu hệ component này cần chạy thành công trên những môi trường nào? → A: Windows + MuMu là đủ để nghiệm thu Feature 014; kiểm chứng Android ARM64 thật tách sang đợt sau.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Người dùng tạo và tái sử dụng component riêng (Priority: P1)

Tác giả game tạo một khả năng như sức khỏe hoặc chuyển động, đăng ký một lần và
gắn vào nhiều loại PlayObject. Họ có thể gắn nhiều component cùng loại với cấu
hình khác nhau mà không sửa engine hoặc tự điều phối danh sách component.

**Why this priority**: Khả năng mở rộng của người dùng là mục tiêu chính. Chỉ có
một danh sách mesh/camera dựng sẵn không đáp ứng yêu cầu xây engine để sử dụng.

**Independent Test**: Tạo hai loại component không thuộc nhóm dựng sẵn, dùng trên
các loại chủ thể khác nhau và xác nhận hành vi qua cơ chế công khai. Không cần
render scene hoặc import model để kiểm chứng hành trình này.

**Acceptance Scenarios**:

1. **Given** một loại component do người dùng đăng ký, **When** họ gắn cùng loại
   vào hai loại PlayObject khác nhau, **Then** cả hai hoạt động theo cấu hình riêng
   mà không cần sửa engine hoặc viết vòng lặp dispatch trong project.
2. **Given** một PlayObject có component sức khỏe mang key "health_main",
   **When** người dùng thêm cùng loại với key "health_backup", **Then** cả hai có
   identity và trạng thái riêng, có thể tìm theo key hoặc liệt kê theo loại.
3. **Given** một component đã tồn tại hoặc đang kết thúc, **When** thêm component
   khác với cùng key trong cùng chủ thể, **Then** yêu cầu bị từ chối mà không thay
   thế component cũ hoặc chạy phần khởi tạo của component bị từ chối.
4. **Given** một loại chưa đăng ký hoặc một ref thuộc chủ thể khác,
   **When** người dùng yêu cầu thêm hoặc tìm trên chủ thể hiện tại,
   **Then** nhận lỗi phân biệt được và chủ thể hiện tại không bị thay đổi.
5. **Given** chủ thể không bật cập nhật nhưng một component của nó có bật,
   **When** lượt cập nhật diễn ra, **Then** component vẫn được cập nhật đúng một
   lần nếu chủ thể và Level vẫn cho phép hoạt động.

---

### User Story 2 - Thêm và gỡ component khi trò chơi đang chạy (Priority: P1)

Tác giả gameplay thêm hoặc gỡ một khả năng trong lúc xử lý sự kiện/cập nhật mà
không làm hỏng lượt điều phối đang chạy. Họ phân biệt được yêu cầu đã được nhận,
component sẵn sàng sử dụng và component đã kết thúc.

**Why this priority**: Thêm/gỡ động là yêu cầu trực tiếp của người dùng và phải
là hành vi chung của engine, thay vì cách xử lý riêng cho từng loại component.

**Independent Test**: Trên một chủ thể đang hoạt động, thêm component từ callback,
quan sát Pending rồi Ready, cho component gỡ chính nó hoặc một component khác,
và xác nhận chủ thể không bị khởi động lại.

**Acceptance Scenarios**:

1. **Given** một chủ thể đang hoạt động, **When** callback của nó thêm component,
   **Then** nhận ref Pending, không có callback khởi tạo lồng ngay trong lệnh thêm,
   và component chỉ trở thành Ready sau lượt điều phối hợp lệ kế tiếp.
2. **Given** đang duyệt một tập component đã xác định,
   **When** một component thêm component mới, **Then** thành viên mới không tự
   tham gia tập đang duyệt và không tạo chuỗi khởi tạo đệ quy không giới hạn.
3. **Given** component A được cập nhật trước B, **When** A gỡ B trước lượt của B,
   **Then** B không tiếp tục cập nhật trong lượt đó; việc dọn dẹp không chạy bên
   trong callback của A.
4. **Given** một ref hoặc quyền truy cập tạm thời còn được giữ,
   **When** yêu cầu gỡ đích được nhận, **Then** quyền sử dụng thông thường của đích
   hết hiệu lực ngay; yêu cầu gỡ lặp lại không chạy lại lifecycle hoặc đổi lý do
   kết thúc đầu tiên.
5. **Given** component mới gặp lỗi trong khởi tạo hoặc bắt đầu hoạt động,
   **When** lỗi được xử lý, **Then** component mới được dọn theo các bước đã vào,
   lỗi vẫn quan sát được và chủ thể đang chơi không bị bắt đầu lại.
6. **Given** một component đã được gỡ và key chỉ được tái sử dụng sau khi dọn xong,
   **When** một component mới nhận cùng key, **Then** ref cũ không thể truy cập
   thành viên mới.
7. **Given** quyền sử dụng tạm thời đã hết callback hoặc lời gọi tới từ luồng
   không được phép, **When** cố đọc/sửa component,
   **Then** thao tác bị từ chối mà không đổi trạng thái component hay owner.

---

### User Story 3 - Vòng đời và đóng chủ thể có thể dự đoán (Priority: P1)

Người dùng dựa vào một vòng đời thống nhất cho cả component khai báo sẵn và
component thêm lúc chạy. Hủy PlayObject, unload Level hoặc kết thúc phiên phải
dọn đúng các thành phần liên quan mà vẫn giữ các chủ thể độc lập hoạt động.

**Why this priority**: Lắp ghép chỉ hữu ích khi ownership, lỗi và kết thúc không
buộc người dùng tự phối hợp việc giải phóng từng phần.

**Independent Test**: Ghi lại các bước lifecycle của một chủ thể và thành phần,
gây lỗi tại từng bước, rồi gỡ component, hủy chủ thể, unload Level và đóng phiên.

**Acceptance Scenarios**:

1. **Given** một chủ thể có tập component ban đầu hợp lệ,
   **When** bắt đầu hoạt động, **Then** component được chuẩn bị trước bước chuẩn
   bị của chủ thể và được bắt đầu trước bước bắt đầu của chủ thể; mỗi bước chỉ
   được gọi đúng số lần đã quy định.
2. **Given** việc chuẩn bị của một thành viên bắt buộc thất bại,
   **When** bộ khởi tạo ban đầu được xử lý, **Then** không công bố một chủ thể
   hoặc quần thể ban đầu bị khuyết thành viên và mọi phần đã tạo được dọn đúng.
3. **Given** chủ thể hoặc Level bị đóng,
   **When** engine kết thúc các thành viên, **Then** mọi bước Stop cần thiết
   hoàn tất trước bất kỳ Release nào trong tập đang đóng; component được Release
   trước bước Release của chủ thể.
4. **Given** một component báo lỗi khi cập nhật, **When** kết thúc phần bị lỗi,
   **Then** lỗi được giữ lại, các thành viên độc lập đủ điều kiện tiếp tục, và
   các bước đã thử không bị phát lại.
5. **Given** việc dọn chưa chứng minh được an toàn,
   **When** engine tiếp tục xử lý kết thúc, **Then** không giải phóng sớm phần còn
   được sử dụng và không tiếp tục công bố gameplay mới dựa trên trạng thái chưa
   an toàn.
6. **Given** chỉ surface trình bày được tạo lại,
   **When** gameplay tiếp tục, **Then** identity của chủ thể/component và trạng
   thái gameplay được giữ; nếu cả phiên hoặc World được thay, các ref thuộc
   phạm vi cũ hết hiệu lực theo đúng phạm vi đó.
7. **Given** component thuộc một Level candidate chưa được công bố,
   **When** nó yêu cầu tác động vượt phạm vi hoặc phát sinh công việc được phép,
   **Then** tác động vượt phạm vi bị từ chối; công việc được phép chưa tác động
   survivor trước commit và bị hủy nếu candidate rollback.

---

### User Story 4 - Ghép thành phần có vị trí thành cây attachment (Priority: P2)

Người dựng đối tượng ghép các phần có vị trí theo cha/con, trong khi các phần
thuần hành vi vẫn thuộc cùng PlayObject mà không cần transform. Họ có thể di
chuyển cả đối tượng hoặc một nhánh con độc lập.

**Why this priority**: Đây là nền để một đối tượng chứa nhiều phần hình học và
camera mà không biến từng phần thành một chủ thể gameplay độc lập.

**Independent Test**: Ghép root, hai nhánh con và một cháu; di chuyển/đổi parent/gỡ
một nhánh rồi so sánh vị trí và tập thành viên còn sống. Không cần mesh để thử.

**Acceptance Scenarios**:

1. **Given** một chủ thể có component hành vi và các component có vị trí,
   **When** dựng cây attachment, **Then** chỉ thành phần có vị trí tham gia cây;
   tất cả vẫn giữ chủ sở hữu ban đầu.
2. **Given** một root với nhánh con và cháu, **When** đổi transform của root,
   **Then** các phần con đi theo; đổi transform của một nhánh không làm thay đổi
   transform tương đối của nhánh độc lập.
3. **Given** hai parent hợp lệ trong cùng chủ thể,
   **When** đổi parent với lựa chọn giữ vị trí tương đối hoặc giữ vị trí thế giới,
   **Then** kết quả sau khi áp dụng tuân theo đúng lựa chọn; giữ vị trí thế giới
   được tính từ trạng thái đã ổn định tại thời điểm áp dụng.
4. **Given** parent tạo chu kỳ, không có vị trí, thuộc chủ thể khác, đang kết thúc
   hoặc có transform không thể dùng cho phép đổi parent đã chọn,
   **When** yêu cầu được xử lý, **Then** lỗi được báo rõ và không áp dụng một phần
   thay đổi vào quan hệ hoặc vị trí cũ.
5. **Given** một nhánh đang có con,
   **When** yêu cầu gỡ với lựa chọn từ chối nếu còn con, **Then** cây giữ nguyên;
   **When** chọn gỡ cả nhánh, **Then** các hậu duệ trong nhánh kết thúc mà không
   hủy chủ thể hoặc nhánh độc lập.
6. **Given** một lệnh đổi parent được nhận nhưng chưa áp dụng,
   **When** parent biến mất hoặc người dùng gửi thêm lệnh khác,
   **Then** quan sát được kết quả/hủy của lệnh trước và quy tắc từ chối lệnh đang
   xung đột; không có thay đổi hoặc thử lại âm thầm.
7. **Given** kết quả terminal của lệnh trước còn được giữ,
   **When** lệnh tiếp theo của cùng scene component được nhận,
   **Then** kết quả cũ hết khả năng tra cứu; token cũ không trả kết quả của lệnh mới.
8. **Given** root ổn định của một owner,
   **When** yêu cầu gỡ, đổi tên, chuyển parent hoặc thay root,
   **Then** phiên bản đầu từ chối và giữ nguyên root cùng các thành viên còn sống.

---

### User Story 5 - Mesh và camera là các thành phần dựng sẵn (Priority: P2)

Người dùng ghép các phần hiển thị mesh và camera bằng cùng cơ chế component như
các loại tự viết. Họ gán tài nguyên/cấu hình thay vì viết class mới cho mỗi mesh.

**Why this priority**: Chứng minh component framework phục vụ việc dựng nội dung,
đồng thời đưa mesh/camera ra khỏi các nhánh xử lý riêng trong project mẫu.

**Independent Test**: Dùng nội dung đã được đóng gói hiện có để ghép bốn phần mesh
và một camera vào một chủ thể, rồi thay đổi trạng thái từng phần và lựa chọn view.

**Acceptance Scenarios**:

1. **Given** nhiều mesh component tham chiếu cùng asset,
   **When** đặt chúng với transform hoặc material khác nhau trong phạm vi hỗ trợ,
   **Then** mỗi instance có trạng thái riêng và thay đổi một instance không sửa
   asset hoặc làm biến đổi instance độc lập.
2. **Given** các mesh component có cờ hiển thị riêng,
   **When** ẩn rồi hiện chủ thể, **Then** toàn bộ hiển thị bị chặn rồi khôi phục
   theo cờ riêng từng phần; cờ cập nhật không bị thay đổi theo.
3. **Given** một camera đang được chọn,
   **When** thêm camera khác, **Then** camera đang chọn không bị chiếm tự động;
   khi người dùng chọn camera mới hợp lệ thì view sử dụng transform/thông số của nó.
4. **Given** camera đang dùng bị gỡ hoặc Level của nó ngừng được công bố,
   **When** dựng frame kế tiếp, **Then** camera cũ không còn được dùng và không có
   lựa chọn camera thay thế tùy ý; kết quả không có view hợp lệ được xác định rõ.
5. **Given** mesh hoặc tài nguyên đang tải,
   **When** component gameplay đã Ready, **Then** người dùng vẫn phân biệt được
   phần hiển thị đang tải, đã sẵn sàng hoặc thất bại; không nhận Ready hiển thị chỉ
   dựa vào việc tạo component thành công.
6. **Given** một chủ thể dùng visual/viewpoint cũ cùng các component mới,
   **When** thay đổi visual cũ, **Then** chỉ phần tương thích đó thay đổi, không
   ghi đè material của mọi mesh con hoặc render trùng cùng một phần.

---

### User Story 6 - Khai báo component trong dữ liệu Level (Priority: P2)

Người dùng khai báo loại, key, cấu hình và quan hệ component trong Level. Cùng
một loại component có thể được tạo bằng dữ liệu hoặc thêm khi gameplay đang chạy,
với cùng quy tắc và kết quả quan sát được.

**Why this priority**: Engine cần cung cấp authoring sử dụng lại được, không yêu
cầu người dùng viết phần dựng đối tượng trong project cho mọi instance.

**Independent Test**: Author một Level chứa component hành vi, mesh và camera;
kiểm tra/cook rồi load, sau đó đối chiếu với đối tượng được ghép khi đang chạy.

**Acceptance Scenarios**:

1. **Given** các loại component và cấu hình hợp lệ đã được công bố,
   **When** load Level có khai báo component, **Then** cấu hình, key, ownership và
   attachment được tái tạo đúng; chọn camera khởi đầu chỉ diễn ra khi có khai báo
   hợp lệ cho main Level.
2. **Given** dữ liệu có loại/phiên bản lạ, key trùng, parent sai, chu kỳ hoặc asset
   dependency không hợp lệ,
   **When** kiểm tra nội dung trước khởi tạo,
   **Then** lỗi được chỉ tới đối tượng/thành phần liên quan trước khi chạy phần
   khởi tạo gameplay của dữ liệu sai.
3. **Given** Level dùng phiên bản định dạng cũ đang được hỗ trợ,
   **When** nội dung được cook/load bằng phiên bản engine mới,
   **Then** ý nghĩa cũ được giữ; thay đổi định dạng mới cần phiên bản và migration
   tường minh, không tự ghi đè source.
4. **Given** cùng loại và cấu hình component,
   **When** tạo từ dữ liệu và tạo lúc chạy,
   **Then** có cùng quy tắc lifecycle, trạng thái và cleanup.
5. **Given** cấu hình component mặc định do chủ thể tạo và các khai báo bổ sung,
   **When** chúng dùng key trùng nhau,
   **Then** bị từ chối thay vì ghi đè ngầm; phiên bản đầu dùng cấu hình tường minh
   của chủ thể để truyền giá trị cho các thành phần mặc định.

---

### User Story 7 - Dùng lại được trong project độc lập và ở giới hạn đã công bố (Priority: P2)

Người dùng áp dụng hệ component vào các project độc lập trên các platform đang
được engine hỗ trợ. Họ biết giới hạn tài nguyên và có kết quả rõ ràng khi vượt
giới hạn mà không làm hỏng các đối tượng đang hoạt động.

**Why this priority**: Khả năng sử dụng engine phải được chứng minh bằng các
consumer thực, không chỉ một ví dụ được điều chỉnh riêng để chạy.

**Independent Test**: Hai project sở hữu component riêng, dùng cùng cơ chế công
khai; kiểm chứng thêm/gỡ và các trường hợp ở sát/vượt capacity trên cả platform.

**Acceptance Scenarios**:

1. **Given** hai project độc lập và mỗi project có ít nhất một loại component
   riêng ngoài built-ins, **When** dùng loại đó trên ít nhất hai loại chủ thể,
   **Then** không sửa engine hoặc sao chép dispatcher giữa các project.
2. **Given** hệ thống đang ở giới hạn chủ thể/component/key/command đã công bố,
   **When** có yêu cầu đầu tiên vượt giới hạn,
   **Then** bị từ chối trước phần khởi tạo mới, không công bố một phần hoặc làm
   mất thành viên đang hoạt động.
3. **Given** cùng các hành trình được hỗ trợ trên Windows và Android,
   **When** chạy các trường hợp tương ứng,
   **Then** quy tắc trạng thái, ownership, attachment và lifecycle nhất quán;
   kết quả build, chạy và quan sát hình ảnh được ghi nhận riêng.
4. **Given** một lượt xử lý có delta bằng không,
   **When** có thao tác vòng đời đã đến lượt xử lý,
   **Then** các thao tác đó vẫn tiến triển theo boundary hợp lệ, không cần cập
   nhật chuyển động hoặc phát lại lifecycle để giải phóng chúng.

### Edge Cases

- Một component được thêm rồi gỡ trước khi Prepare hoặc Start được gọi.
- Component gỡ chính nó, gỡ peer chưa đến lượt hoặc yêu cầu hủy owner từ callback.
- Owner/Level bị đóng khi còn component Pending, lệnh attachment và cấu hình đang chuẩn bị.
- Ref cũ gặp thành viên mới dùng cùng key sau khi identity cũ đã được thu hồi.
- Bộ đếm identity/yêu cầu đến trần; không được quay vòng để một ref hoặc token cũ trở lại hợp lệ.
- Callback/constructor/cleanup ném lỗi; lỗi không được biến thành thành công hoặc xóa lý do kết thúc trước.
- Parent bị gỡ sau khi lệnh attachment được nhận nhưng trước lúc áp dụng.
- Hai lệnh topology khác nhau được gửi cho cùng component khi lệnh trước còn pending.
- Transform chứa giá trị không hữu hạn; parent không khả nghịch khi cần giữ vị trí thế giới.
- Parent xoay và scale không đồng nhất làm KeepWorld cần shear; phải từ chối nguyên trạng nếu không biểu diễn được bằng transform đang hỗ trợ.
- Gỡ root, đổi root hoặc gắn sang owner/Level khác trong phiên bản chưa hỗ trợ.
- Tìm component sai loại, dùng quyền truy cập sau callback hoặc từ luồng không được phép.
- Chạm giới hạn ngay khi phải tạo cả owner và root bắt buộc; không được để lại owner thiếu root.
- Một chủ thể dùng nhiều asset nhưng tất cả Level/component vẫn phải chia sẻ giới hạn tổng.
- Camera bị ẩn qua visibility của owner nhưng chưa bị gỡ; visibility của mesh không được tự đổi lựa chọn camera.
- Làm mới surface trong lúc asset đang tải hoặc trong lúc một component đang kết thúc.
- Cấu hình mặc định và khai báo dữ liệu trùng key; không suy ra cơ chế override không được công bố.
- Preflight dữ liệu sai có thể giữ World cũ; lỗi sau khi World cũ đã đóng không được tuyên bố phục hồi gameplay cũ.

## Requirements *(mandatory)*

### Scope and Governance

Phạm vi feature là nền component mở rộng được cho người dùng, bao gồm component
thuần hành vi, thành phần có vị trí, adapter mesh/camera ban đầu, tạo/gỡ động và
authoring bằng dữ liệu. Component là khả năng ở tầng gameplay; storage kỹ thuật,
tài nguyên và render tiếp tục tuân theo các contract engine hiện hành.

[ADR-0027](../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
đã được chủ repository chấp thuận tường minh ngày 2026-11-07 cho toàn bộ phạm vi
owner. Bằng chứng nằm trong ADR; spec không tự tạo phê duyệt hoặc xác nhận
implementation đã hoàn thành. Hợp đồng mục tiêu và hành vi hiện có được tách rõ.

Kiểm tra tuân thủ [constitution](../../.specify/memory/constitution.md):

- Phạm vi yêu cầu giữ hướng phụ thuộc và phân biệt game-specific behavior với
  khả năng engine cung cấp cho người dùng.
- Giữ identity/ownership rõ ràng, dữ liệu render đã trích xuất, Foundation
  containment và các kết quả lỗi/nghiệm thu đúng nghĩa.
- Những thay đổi cross-module, lifecycle, ownership và persistent format chỉ
  được triển khai sau khi ADR tương ứng được Accepted và tài liệu được đồng bộ.
- Planning phải nêu kiểm chứng phù hợp, compatibility/migration và cách giữ
  generated output ngoài source; checklist yêu cầu không thay thế các bằng chứng đó.

### Functional Requirements

- **FR-001**: Hệ thống MUST cho phép người dùng định nghĩa và đăng ký loại component mới mà không sửa danh sách loại hoặc vòng lặp điều phối trong engine.
- **FR-002**: Hệ thống MUST cho phép dùng cùng loại component đã đăng ký trên nhiều loại PlayObject; component dùng trong dữ liệu phải có khai báo cấu hình/phiên bản hợp lệ ngoài khả năng tạo lúc chạy.
- **FR-003**: Hệ thống MUST phân biệt component hành vi không có vị trí và component có vị trí; component hành vi không bắt buộc có transform để tồn tại hoặc cập nhật.
- **FR-004**: Mỗi component MUST có đúng một PlayObject owner không đổi trong suốt vòng đời và thuộc cùng World/Level với owner.
- **FR-005**: Người dùng MUST có thể thêm nhiều component cùng loại với key khác nhau trong một owner; key trùng hoặc dành riêng phải bị từ chối mà không thay thế thành viên cũ.
- **FR-006**: Người dùng MUST tìm được component theo identity/key và liệt kê theo loại; nếu vùng nhận kết quả không đủ thì phải biết dung lượng cần thiết thay vì nhận danh sách bị cắt âm thầm.
- **FR-007**: Hệ thống MUST phân biệt Pending, Ready, Ending và Expired; chỉ trạng thái Ready tương thích mới cấp quyền sử dụng tạm thời, không biến một ref vừa nhận thành đối tượng dùng được ngay.
- **FR-008**: Phần khởi tạo component MUST chỉ nhận cấu hình; việc tạo đối tượng component không tự cấp quyền gameplay hoặc chạy lifecycle lồng trong thao tác thêm.
- **FR-009**: Hệ thống MUST cung cấp bước dựng tập component mặc định trước chuẩn bị gameplay, kiểm tra đồ thị trước Prepare và từ chối key trùng giữa các nguồn thay vì override ngầm.
- **FR-010**: Component thêm trong một callback thông thường MUST được chuẩn bị/bắt đầu ở lượt điều phối hợp lệ kế tiếp; không tham gia lại tập đang duyệt hoặc khởi động lại owner.
- **FR-011**: Hệ thống MUST tự điều phối cập nhật theo thứ tự ổn định: owner trước, component Ready đủ điều kiện sau theo thứ tự tạo; bật cập nhật owner và từng component là độc lập, component mặc định không cập nhật.
- **FR-012**: Thêm mới hoặc thay đổi cây từ candidate đang chuẩn bị MUST không tác động ngoài phạm vi cho phép; công việc chỉ được công bố sau commit và bị hủy khi rollback.
- **FR-013**: Yêu cầu gỡ được nhận MUST làm đích ngừng cập nhật/hiển thị và hết quyền sử dụng thông thường ngay; Stop/Release chỉ chạy sau khi các author stack đang dùng đã kết thúc.
- **FR-014**: Gỡ lặp lại MUST có tính idempotent, giữ lý do kết thúc đầu tiên và không phát lại bước lifecycle đã thử.
- **FR-015**: Component được vào Prepare MUST được Release đúng một lần; chỉ Start thành công mới yêu cầu Stop, và mọi Stop trong tập đóng phải trước mọi Release.
- **FR-016**: Trong tập ban đầu hợp lệ, component MUST được Prepare trước owner Prepare và Start trước owner Start; các quan hệ cha/con được xử lý parent-first, hòa thứ tự bằng thứ tự tạo. Owner Prepare không nhận quyền sử dụng Ready cho component còn Prepared; phối hợp sau khi các thành phần bắt đầu dùng bước Start của owner.
- **FR-017**: Lỗi ở tập component bắt buộc ban đầu MUST ngăn công bố quần thể ban đầu bị khuyết; lỗi Prepare/Start của component thêm lúc chạy phải dọn phần mới mà không khởi động lại owner đang chơi.
- **FR-018**: Lỗi cập nhật của component MUST được giữ lại và kết thúc phần lỗi; các thành viên độc lập đủ điều kiện được tiếp tục. Lỗi phần gốc kết thúc owner; lỗi phần có vị trí kết thúc nhánh của nó.
- **FR-019**: Đóng owner/Level/phiên MUST kết thúc mọi component liên quan; Stop owner trước các component của nó, Stop/Release component theo con-trước/đảo thứ tự tạo, Release root cuối trong các component rồi Release owner.
- **FR-020**: Nếu cleanup chưa an toàn, hệ thống MUST giữ phần còn được sử dụng và không cho phép tiếp tục công bố gameplay mới dựa trên cleanup chưa được chứng nhận; lỗi author đã dọn an toàn vẫn phải được báo.
- **FR-021**: Mọi thao tác MUST kiểm tra component/owner identity, generation, kiểu, phạm vi và quyền của callback; ref cũ, sai owner/World/Level hoặc quyền truy cập đã hết hạn không được truy cập thành viên mới hay rộng quyền qua owner.
- **FR-022**: Thao tác từ luồng không được phép hoặc từ giai đoạn không có quyền MUST bị từ chối mà không sửa trạng thái; giữ quyền truy cập tạm thời sau callback không kéo dài lifetime.
- **FR-023**: Hệ thống MUST công bố giới hạn aggregate cho component, thành viên mỗi owner, kiểu, lệnh và dữ liệu chuẩn bị; từ chối vượt giới hạn trước constructor mới, tính cả root bắt buộc và không nhân giới hạn theo Level/component.
- **FR-024**: Key và reservation của thành viên Ending MUST chỉ được tái sử dụng sau khi dọn xong; một identity mới dùng cùng key không được làm ref cũ hợp lệ trở lại.
- **FR-025**: Mỗi PlayObject MUST có root vị trí ổn định; trong phiên bản đầu người dùng không được gỡ, đổi tên, chuyển parent hoặc thay root độc lập với owner.
- **FR-026**: Scene attachment MUST chỉ nối các thành phần có vị trí cùng owner/Level, không tạo chu kỳ hoặc chuyển ownership; parent không hợp lệ phải bị từ chối mà không sửa một phần đồ thị.
- **FR-027**: Đổi parent MUST có lựa chọn giữ vị trí tương đối hoặc vị trí thế giới, áp dụng ở boundary đã công bố; giữ vị trí thế giới dùng trạng thái ổn định tại lúc áp dụng và từ chối kết quả không tính hợp lệ hoặc không biểu diễn được bằng translation/rotation/scale đang hỗ trợ, không tự xấp xỉ làm thay đổi hình học.
- **FR-028**: Lệnh đổi cây MUST phân biệt đã nhận với đã áp dụng, cung cấp kết quả/hủy quan sát được và không thử lại ngầm. Mỗi scene component chỉ có một lệnh topology pending và một kết quả cuối; lệnh mới xung đột bị từ chối, kết quả terminal cũ hết khả năng tra cứu khi lệnh tiếp theo được nhận.
- **FR-029**: Gỡ thành phần có con MUST hỗ trợ lựa chọn từ chối nếu còn con hoặc gỡ cả nhánh gồm hậu duệ Pending; không tự hủy owner hoặc nhánh độc lập.
- **FR-030**: Transform root/parent MUST tác động đúng lên con; đổi nhánh riêng không sửa nhánh khác. Việc hiển thị hiệu lực phải kết hợp điều kiện owner, Level và cờ cục bộ mà không ghi đè các cờ cập nhật/hiển thị riêng.
- **FR-031**: Hệ thống MUST cung cấp mesh component dùng cơ chế chung, cho phép nhiều instance tham chiếu asset đã đóng gói và có trạng thái riêng. Phạm vi đầu tiên là cả mesh với một material; tính năng chưa hỗ trợ phải báo rõ thay vì bỏ phần hình học.
- **FR-032**: Người dùng MUST quan sát được trạng thái tài nguyên/hiển thị riêng của mesh component; gameplay Ready hoặc nội dung sẵn sàng ở một bước trước không đủ để báo hiển thị Ready.
- **FR-033**: Hệ thống MUST cung cấp camera component có vị trí/thông số phối cảnh riêng và lựa chọn active camera tường minh; thêm camera không tự thay view hiện tại hoặc chiếm view trong additive activation.
- **FR-034**: Khi camera đang chọn bị gỡ hoặc ngừng được công bố, hệ thống MUST bỏ lựa chọn đó và tạo kết quả không có view hợp lệ đã xác định; không dùng ref camera cũ hoặc tự chọn camera khác.
- **FR-035**: Dữ liệu Level MUST khai báo được component type/version, key, cấu hình, cờ cập nhật và quan hệ scene; main Level có thể chọn camera được khai báo tường minh trong component graph của owner đã chỉ định, để kiểm tra trước khởi tạo; không nhân đôi thông số lens ở nhiều nơi.
- **FR-036**: Dữ liệu loại/phiên bản/key/parent/cycle/transform/dependency sai MUST bị phát hiện trước gameplay construction của dữ liệu đó và có chẩn đoán chỉ tới thành viên liên quan. Preflight thất bại trước đóng World cũ phải giữ publication cũ; lỗi sau đóng không được báo đã khôi phục World cũ.
- **FR-037**: Dữ liệu mới MUST có version/migration tường minh và không đổi nghĩa Level cũ. Đối tượng tạo từ dữ liệu hoặc lúc chạy phải đi qua cùng quy tắc ownership/lifecycle; root visual kiểu cũ không được trộn ngầm vào khai báo mesh component mới.
- **FR-038**: Các hành vi visual/viewpoint cũ đang được hỗ trợ MUST được giữ; thao tác visual cũ chỉ tác động phần tương thích đó, không ghi đè toàn bộ component con hoặc render trùng.
- **FR-039**: Mọi cấu hình, công việc chuẩn bị và tài nguyên liên quan component MUST được tính trong giới hạn tổng hiện có theo contract; gỡ logic không cho phép giải phóng tài nguyên còn người sử dụng.
- **FR-040**: Surface reload MUST giữ identity/trạng thái/lifecycle gameplay của owner và component; thay World/Level/phiên phải vô hiệu đúng phạm vi cũ mà không tái gắn ref cũ sang quần thể mới.
- **FR-041**: Các lượt xử lý không có thời gian chuyển động MUST vẫn tiến triển thao tác vòng đời/boundary đã đến lượt, không yêu cầu phát lại callback hoặc bước chuyển động.
- **FR-042**: Hai project độc lập MUST chứng minh mở rộng bằng loại do từng project sở hữu, dùng lại trên nhiều owner, qua cùng cơ chế công khai mà không sao chép dispatcher.
- **FR-043**: Hành vi component được công bố MUST nhất quán trên Windows và Android. Phạm vi nghiệm thu Feature 014 là Windows và Android trên MuMu; kiểm chứng Android ARM64 thật được tách sang đợt sau và không chặn đóng feature này. Giữ các cấu hình/profile và build graph Android hiện có; build, native execution, hình ảnh và device scope được báo riêng, không suy kết quả trên MuMu thành Passed cho thiết bị thật.
- **FR-044**: Chẩn đoán MUST phân biệt lỗi đăng ký/admission, khởi tạo, lifecycle, quyền truy cập, attachment và hiển thị, kèm owner/component/type/key liên quan; trạng thái lịch sử/quan sát phải có giới hạn được công bố.

### Key Entities *(include if feature involves data)*

- **PlayObject owner**: Chủ thể gameplay sở hữu tập component, phạm vi World/Level và root vị trí.
- **Component type**: Khả năng có thể dùng lại, có identity kiểu và quy tắc đăng ký/cấu hình theo phiên bản.
- **Component member**: Một lần gắn component vào owner, có key, cấu hình, identity, cờ cập nhật và trạng thái vòng đời riêng.
- **Scene attachment**: Quan hệ parent/local placement giữa các thành phần có vị trí cùng owner; không phải quan hệ chuyển quyền sở hữu.
- **Component reference và quyền sử dụng tạm thời**: Cách nhận diện một thành viên và quyền truy cập có phạm vi, không giữ thành viên sống hoặc tái gắn sang identity mới.
- **Mutation request/outcome**: Yêu cầu thay đổi đang chờ và kết quả quan sát được, với khả năng giữ kết quả hữu hạn.
- **Mesh component**: Thành phần hiển thị tham chiếu mesh/material dùng chung và giữ trạng thái instance/hiển thị riêng.
- **Camera component và active view**: Thành phần có vị trí/lens settings và lựa chọn nhìn đang có hiệu lực, không đồng nhất với việc component tồn tại.
- **Authored component composition**: Tập khai báo type/version/key/settings/parent và dependencies trong một owner của Level.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Hai project độc lập, mỗi project có ít nhất một loại component riêng ngoài built-ins, dùng được loại đó trên ít nhất hai loại owner khác nhau mà không chỉnh engine hoặc tự điều phối vòng lặp component.
- **SC-002**: Trong 100 chu kỳ thêm–Ready–sử dụng–gỡ liên tiếp, không có callback trùng, truy cập bằng ref cũ sang thành viên mới hoặc tăng số thành viên sống sau khi mỗi chu kỳ đã dọn xong.
- **SC-003**: Một chủ thể ghép được ít nhất bốn phần mesh và một camera; bộ trường hợp di chuyển root/nhánh, đổi parent và gỡ nhánh cho 100% kết quả vị trí, ownership và tập thành viên còn lại đã quy định.
- **SC-004**: 100% trường hợp chạm giới hạn đã công bố và yêu cầu đầu tiên vượt mỗi giới hạn cho kết quả đúng: yêu cầu vượt bị từ chối trước khởi tạo mới, không mất thành viên hợp lệ hoặc công bố một phần.
- **SC-005**: Cùng tập cấu hình component tạo bằng dữ liệu và lúc chạy có kết quả tương đương về key, trạng thái, attachment và lifecycle trong toàn bộ các trường hợp chấp nhận được nêu.
- **SC-006**: Toàn bộ nhóm dữ liệu sai ở Story 6 bị từ chối trước gameplay construction của dữ liệu sai, có chẩn đoán xác định được thành viên và không tự sửa/ghi đè source của người dùng.
- **SC-007**: Mọi bước lifecycle đã được vào đều được kết thúc đúng quy tắc trong các trường hợp lỗi; mọi Stop bắt buộc trước mọi Release, và không trường hợp cleanup chưa an toàn nào được báo đã giải phóng hoàn tất.
- **SC-008**: Surface reload giữ mọi identity gameplay phải được giữ; unload/thay phạm vi làm mọi quyền truy cập cũ cần hết hạn thực sự hết hạn. Thêm camera không đổi view tự động và gỡ active camera không dùng lại view cũ.
- **SC-009**: Các Level/visual/viewpoint/profile cũ trong phạm vi hỗ trợ tiếp tục giữ ý nghĩa đã công bố; không có phần mesh bị render hai lần do lớp tương thích.
- **SC-010**: Các hành trình hỗ trợ được kiểm chứng trên Windows và Android trên MuMu với cùng kết quả quan sát về component trong các cấu hình/profile áp dụng. Windows + MuMu đủ để nghiệm thu Feature 014; kiểm chứng Android ARM64 thật là công việc riêng cho đợt sau, không được ghi Passed khi chưa chạy. Kết quả chỉ mang phạm vi platform/device đã quan sát, không kèm cam kết FPS hoặc hỗ trợ thiết bị thật chưa đo.

## Assumptions

- Người dùng chính là tác giả game/nội dung cần ghép capability của engine và
  component do họ viết; việc có editor đồ họa không phải điều kiện của feature.
- Nghiệm thu Feature 014 dùng Windows và MuMu. Thiết bị Android ARM64 thật không
  phải điều kiện đóng feature; các nghĩa vụ/ghi nhận kiểm chứng thiết bị thật
  trong lịch sử vẫn giữ nguyên, không được hoàn tất hoặc đổi nghĩa bởi lựa chọn này.
- Bản đầu giữ root vị trí hiện có và không cho thay root; nhiều phần nằm dưới
  root vẫn ghép/di chuyển độc lập được. Đây là ranh giới v1, không phải tuyên bố
  tương đương mọi thao tác thay gốc của Unreal.
- Component không chuyển giữa owner; attachment chéo owner/Level chưa thuộc
  feature. Owner là nơi sở hữu, còn parent là quan hệ không gian.
- Đích camera lưu trong Level phải là component được khai báo trong dữ liệu.
  Camera chỉ được sinh bởi code mặc định có thể được chọn sau khi công bố; không
  giả định công cụ kiểm tra dự đoán được kết quả của code đó.
- Mesh adapter ban đầu dùng nội dung đã cook/package với một material cho cả mesh.
  Geometry sections, nhiều material slot, material inheritance/PBR và importer
  model sẽ là feature tiếp theo.
- Không có implicit override khi key trùng; cấu hình mặc định được truyền tường
  minh qua cấu hình owner. Prefab/template inheritance và patch component mặc định
  theo instance chưa thuộc phiên bản này.
- Các giới hạn mục tiêu từ ADR Accepted là 8192 component tổng, 64 component mỗi
  owner gồm root; giữ giới hạn hiện có cho owner, command, type và các budget
  aggregate. Planning phải kiểm chứng chúng phù hợp resource profile trước khi
  triển khai, không coi chúng là số đo hiệu năng hoặc acceptance đã có.
- Delta bằng không vẫn là một lượt xử lý hợp lệ cho vòng đời; không yêu cầu
  component chuyển động được gọi Update khi không có thời gian chuyển động.
- Quyền dùng giá trị/ref không kéo dài lifetime. Những hạn chế về callback,
  thread và cleanup được áp dụng nhất quán với contract hiện hành.
- Việc viết spec không đánh dấu hai consumer, runtime, codec hoặc kiểm chứng
  platform là đã triển khai.

### Dependencies and Exclusions

- [ADR-0027 Accepted](../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
  ghi phê duyệt thực tế; đồng bộ hợp đồng mục tiêu là T002, kiểm chứng layout là G1.
- [Gameplay lifecycle](../../Docs/Architecture/Contracts/gameplay-lifecycle.md),
  [Level management](../../Docs/Architecture/Contracts/level-management.md),
  [rendering](../../Docs/Architecture/Contracts/rendering.md) và
  [resource profile](../../Docs/Validation/resource-budgets.md) là các contract nền
  phải được bảo toàn hoặc thay đổi tường minh qua quyết định được chấp nhận.
- Không đưa UObject/reflection/code generation/GC, generic ECS mới, một simulation
  World khác hoặc renderer duyệt cây gameplay vào phạm vi yêu cầu này.
- Không bao gồm root replacement, cross-owner/socket/skeletal attachment, tự động
  suy dependency hoặc tick graph, runtime type hot reload, save-state runtime,
  networking, editor UI, physics/audio hay import model.
- Spec chỉ xác định hành vi/kết quả và điều kiện nghiệm thu. Kế hoạch sẽ quyết
  định giao diện cụ thể, cấu trúc dữ liệu và phân chia công việc.
