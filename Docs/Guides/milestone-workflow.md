# JetEngine Milestone Workflow & Prompt Templates

Quy trình thực hiện chặng (milestone) gọn nhẹ cho JetEngine dưới [Constitution 5.0.0](../Architecture/RULES.md) — **không cồng kềnh như Spec Kit**, chỉ giữ đúng những điểm dừng có giá trị thực tế và đi kèm bộ prompt mẫu để copy/chỉnh sửa cho từng session.

---

## 1. Nguyên tắc tối giản

1. **Tối đa 1–2 file tài liệu / chặng**:
   - **1 Design Note (1–2 trang)** trong [Docs/Designs/](../Designs/README.md) gồm Scope, Format/API và danh sách 2–4 lát cắt (Vertical Slice).
   - **1 ADR (<= 1 trang)** trong [Docs/Architecture/Decisions/](../Architecture/Decisions/README.md) — *chỉ viết khi đổi format lưu trữ, public contract hoặc module dependency*.
2. **Chỉ 2 điểm duyệt chính**: duyệt Design Note trước khi code, và review `git diff` độc lập trước khi merge.
3. **Mỗi session = 1 mục tiêu rõ ràng**: xong việc thì commit ngay, không kéo lê một hội thoại quá dài gây loãng context và tốn token.
4. **Query-First & Verify trung thực**: luôn bám [AGENTS.md](../../AGENTS.md) (`Tools/Agent/je-query.py` và `Scripts/Verify.ps1`).

---

## 2. Sơ đồ 3 Pha & Phân chia Session

```text
[Session 1: Thiết kế]   /grill-me (chốt kỹ thuật) ──► /plan (viết Design Note + ADR) ──► Commit docs
                                                                                              │
[Session 2..N: Code]    Implement Slice 1 + Verify Fast + Commit ──► Slice 2 ... ──► Slice K  │
                                                                                              │
[Session cuối: Ship]    Review git diff độc lập ──► Fix + Verify PR + Smoke ──► Update docs & Merge
```

| Session | Pha | Mục tiêu | Đầu ra |
| :--- | :--- | :--- | :--- |
| **Session 1** | Thiết kế | `/grill-me` chốt kỹ thuật → `/plan` tạo nhánh + viết Design Note (+ ADR nếu cần) | Commit tài liệu thiết kế trên `feat/<ten-nhanh>` |
| **Session 2** *(thêm Session 3 nếu chặng lớn)* | Implement | Code lần lượt từng Vertical Slice + unit test + `Verify.ps1 -Tier Fast` | Mỗi slice xanh = 1 commit gọn |
| **Session cuối** | Review & Ship | Review độc lập `git diff main...HEAD` → fix → `Verify.ps1 -Tier PR` + smoke → update docs | Full PR gate PASS, sẵn sàng merge về `main` |

*(Với chặng nhỏ chỉ có 1–2 slice, có thể gộp thành 2 session: Session 1 Thiết kế + Code, Session 2 Review & Ship.)*

---

## 3. Bộ 5 Prompt Template chuẩn

Thay các biến trong dấu `<...>` trước khi dán vào chat. Bạn có thể tự do sửa trực tiếp file này khi muốn điều chỉnh thói quen làm việc.

### Prompt 1A — Session 1: Hỏi ngược & Chốt quyết định kỹ thuật (`/grill-me`)

> Mở **Session mới**, dán nguyên khối dưới đây:

```text
/grill-me
Tôi chuẩn bị thực hiện chặng <M7 — Tên chặng> theo mục tiêu trong Docs/ROADMAP.md.

Hãy dùng `Tools/Agent/je-query.py` khảo sát nhanh các module liên quan (không đọc cả file lớn), rồi phỏng vấn tôi để chốt toàn bộ các quyết định kỹ thuật còn mở (thư viện, format file/binary/TOML, edge case, migration dữ liệu cũ, giới hạn scope).

Yêu cầu:
- Mỗi lượt hỏi ngắn gọn, đưa phương án khuyến nghị + lý do rõ ràng.
- Không hỏi lại những điểm đã chốt trong Docs/ROADMAP.md.
- Dừng khi mọi quyết định kỹ thuật đã rõ để tôi chuyển sang bước /plan.
```

---

### Prompt 1B — Session 1 (tiếp): Lên Plan & Viết Design Note / ADR (`/plan`)

> Sau khi trả lời xong các câu hỏi ở Prompt 1A, dán tiếp trong **cùng Session 1**:

```text
/plan
Dựa trên các quyết định vừa chốt, hãy lập kế hoạch thực hiện cho chặng <M7>:

1. Tạo nhánh `feat/<ten-nhanh>` từ `main`.
2. Viết 1 ADR ngắn (<= 1 trang) trong `Docs/Architecture/Decisions/` (chỉ tạo nếu đổi format lưu trữ, public contract hoặc module dependency).
3. Viết 1 Design Note gọn (1–2 trang) trong `Docs/Designs/<slug>.md` gồm:
   - Scope & Non-goals
   - Format / Public API thay đổi
   - Chia thành 2–4 lát cắt (Vertical Slice) độc lập, mỗi slice ghi rõ: file dự kiến sửa, test đi kèm, lệnh `Verify.ps1 -Tier Fast` tương ứng.
4. Không viết code C++ ở bước này. Trình bày tóm tắt để tôi duyệt rồi commit tài liệu lên nhánh.
```

---

### Prompt 2 — Session 2 (và 3): Implement từng lát cắt (Vertical Slice)

> Mở **Session mới** cho sạch context. Nếu slice có phần lõi phức tạp (ví dụ `FilamentBackend`, shader, binary format), có thể đặt `/boost` ở dòng đầu.

```text
Thực hiện **Slice <số>** trong `Docs/Designs/<slug>.md` trên nhánh `feat/<ten-nhanh>` (tham chiếu ADR `<số ADR nếu có>`).

Quy tắc thực hiện:
- Tuân thủ Query-First (`Tools/Agent/je-query.py`) và toàn bộ bất biến trong `AGENTS.md`.
- Chỉ làm đúng phạm vi Slice <số>, không mở rộng sang slice khác hay refactor ngoài phạm vi.
- Viết unit/contract test đi kèm cho mọi hành vi mới hoặc thay đổi.
- Chạy `powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module <Module>` cho đến khi PASS (không bỏ qua hoặc ngụy tạo kết quả lỗi).
- Tóm tắt các file đã đổi, kết quả test, và chờ tôi xác nhận trước khi commit và chuyển sang Slice tiếp theo.
```

---

### Prompt 3 — Session cuối: Review độc lập (`git diff`)

> Mở **Session mới hoàn toàn** để agent review không bị ảnh hưởng bởi lịch sử lúc code. Có thể thêm `/boost` ở dòng đầu nếu chặng thay đổi sâu ở tầng Render/Asset.

```text
Hãy đóng vai Senior Engine Reviewer và review độc lập toàn bộ thay đổi của chặng <M7> trên nhánh `feat/<ten-nhanh>` so với `main` (`git diff main...HEAD`), đối chiếu với `Docs/Designs/<slug>.md`, ADR liên quan và `AGENTS.md`.

Tập trung kiểm tra:
1. Kiến trúc & Biên giới: DAG (`Scripts/Build/JetEngineModules.psd1`), rò rỉ header Filament/Vulkan/Win32/NDK ra `Public/`, độ thuần STL của `Core`.
2. Lifetime & An toàn bộ nhớ: ownership, handle invalidation, thứ tự shutdown, xử lý lỗi khi load/cook thất bại.
3. Đúng spec & Độ phủ test: thiếu edge case, sai coordinate/unit, hoặc thiếu test cho đường dẫn lỗi.
4. Sạch sẽ: file rác/generated bị track, code thừa hoặc comment lỗi thời.

Phân loại phát hiện thành:
- **Blocker** (bắt buộc sửa trước khi merge)
- **Should Fix** (nên sửa ngay)
- **Nit** (tùy chọn)
Kèm đúng đường dẫn file và dòng code. Chưa sửa code cho đến khi tôi chọn mục cần sửa.
```

---

### Prompt 4 — Session cuối (tiếp): Verify toàn diện & Đóng chặng (Ship)

> Chạy trong **cùng Session cuối** sau khi đã sửa xong các mục Blocker / Should Fix từ Prompt 3:

```text
Hoàn tất kiểm chứng và đóng chặng <M7> trên nhánh `feat/<ten-nhanh>`:

1. Chạy full gate: `powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier PR` và báo cáo trung thực từng kết quả.
2. Chạy smoke check thực tế theo tiêu chí Done của <M7> trong `Docs/ROADMAP.md` (Windows <và Android nếu có>).
3. Cập nhật tài liệu đồng bộ:
   - `Docs/Architecture/CAPABILITY-MAP.md` (3–5 dòng)
   - `Docs/Guides/authoring.md` (nếu đổi workflow content)
   - Đánh dấu `Docs/Designs/<slug>.md` thành `Shipped`
   - Cập nhật trạng thái chặng <M7> trong `Docs/ROADMAP.md`
4. Kiểm tra `git status` sạch (không đụng `.claude/`, không dính output sinh ra) và chuẩn bị commit/tóm tắt để merge về `main`.
```

---

## 4. Bảng tra nhanh biến & lệnh phụ trợ

### Biến cần thay trong Prompt
| Biến | Ví dụ cụ thể (cho M7) |
| :--- | :--- |
| `<M7 — Tên chặng>` | `M7 — Content Pipeline 3D (glTF 2.0 + Self-Contained Assets)` |
| `<ten-nhanh>` | `m7-gltf-content-pipeline` |
| `<slug>` | `m7-gltf-content-pipeline` |
| `<số>` | `1`, `2`, `3` |
| `<Module>` | `AssetCooker`, `Asset`, `SceneFramework` |

### Khi nào dùng các Slash Command phụ trợ?
| Lệnh | Khi nào nên dùng |
| :--- | :--- |
| `/compact` | Giữa 2 slice trong cùng Session 2 nếu hội thoại đã dài nhưng chưa muốn mở session mới. |
| `/boost` | Gắn vào **Prompt 2** (slice khó nhất như backend/shader/parser) hoặc **Prompt 3** (review sâu). |
| `/learn` | Chạy sau **Prompt 4**, *chỉ khi* trong chặng vừa rồi bạn phải uốn nắn agent một quy ước quan trọng và muốn agent ghi nhớ cho các chặng sau. |
| `/teamwork` | Chỉ dùng khi chặng có nhiều mảng hoàn toàn độc lập chạy song song được (ví dụ sau này ở M10). Không cần cho M7/M8. |
| `/goal` | Chỉ dùng cho tác vụ đã rõ spec 100% và cần chạy dài tự động (như migrate hàng loạt fixture/test). |

---

## Tài liệu liên quan

- [feature-workflow.md](feature-workflow.md) — Quy trình thực hiện tính năng theo 3 quy mô (S/M/L), bộ prompt chuẩn & template editable
- [DESIGN-GUIDELINES.md](../Architecture/DESIGN-GUIDELINES.md) — 5 thứ tự ưu tiên thiết kế (Boundaries -> Memory -> Performance -> SOLID -> Patterns)
- [ROADMAP.md](../ROADMAP.md) — Lộ trình các chặng M7–M12
- [Designs/README.md](../Designs/README.md) — Template Design Note 1–2 trang
- [Decisions/README.md](../Architecture/Decisions/README.md) — Danh sách ADR đang hiệu lực
- [CAPABILITY-MAP.md](../Architecture/CAPABILITY-MAP.md) — Bản đồ năng lực cần cập nhật cuối mỗi chặng
- [authoring.md](authoring.md) — Hướng dẫn authoring content & level
