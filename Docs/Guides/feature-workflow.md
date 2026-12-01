# JetEngine Solo-Dev Workflow, Prompt Templates & Editable Templates

Quy trình **Solo-Dev Lean** (3 nhịp — 4 prompt cốt lõi) để thực hiện từ bugfix nhỏ đến chặng lớn (`M7–M12`) trong JetEngine dưới [Constitution 5.0.0](../Architecture/RULES.md) và [DESIGN-GUIDELINES.md](../Architecture/DESIGN-GUIDELINES.md).

Mọi quyết định thiết kế đều tuân theo **5 thứ tự ưu tiên bắt buộc** (cao hơn luôn thắng):
`1. Architecture Boundaries (DAG L7->L0, Public/Private)` → `2. Memory Safety & Bounded Resources` → `3. Performance & Hot-Path` → `4. Selective C++ SOLID` → `5. Engine-Idiomatic Patterns`.

> Chỉnh sửa trực tiếp file này theo thói quen làm việc của bạn.

---

## 1. Chọn nhanh theo Quy mô (3 Nhịp — 2 Công tắc)

| Quy mô | Phạm vi điển hình | Luồng dùng | Công tắc bật thêm |
| :--- | :--- | :--- | :--- |
| **Nhỏ (Tier S)** | Bugfix, tweak 1 module (`<100 LOC`, không đổi `Public/` hay DAG) | **Prompt 0** *(1 session, bỏ Design Note)* | Không |
| **Vừa (Tier M)** | Feature chuẩn 1–2 module (component, pass render, loader, tool) | **Prompt 1 → Prompt 2 (lặp theo slice) → Prompt 3** | Không |
| **Lớn (Tier L)** | Subsystem mới, đổi DAG / format bền vững, hoặc chặng `M7–M12` | **Y hệt Tier M** (`Prompt 1 → 2 → 3`) | Bật **`+ ADR`** ở Prompt 1 và **`-Tier Release`** ở Prompt 3 |

```text
[Nhịp 1: Chốt]          Prompt 1 (/grill-me -> /plan -> Design Note 1 trang [+ ADR]) -> Commit docs
                                                       |
[Nhịp 2: Code Slice]    Prompt 2 (Code Public/ + Private/ + Test -> -Tier Fast) -> Commit từng slice
                                                       |
[Nhịp 3: Review & Ship] Session mới -> Prompt 3 (Review git diff -> Fix -> -Tier PR/Release -> Close docs)
```

---

## 2. Bộ 4 Prompt Cốt Lõi (Copy & Edit)

Thay các biến `<...>` trước khi dán: `<Feature>`, `<slug>`, `<branch>`, `<Module>`, `<k>`, `<ADR-NNNN>`.

---

### Prompt 0 — Quick Fix (Tier S: việc nhỏ `<100 LOC`, 1 Session)

```text
Xử lý tác vụ nhỏ: <mô tả bug/tweak>.

1. Dùng `Tools/Agent/je-query.py` định vị nhanh file/symbol liên quan (Query-First).
2. Tóm tắt root cause & hướng sửa trong 3–5 dòng để tôi duyệt (nếu phát hiện cần đổi `Public/` API hoặc DAG, dừng lại báo tôi chuyển sang Prompt 1).
3. Sửa gọn đúng phạm vi theo `Docs/Architecture/DESIGN-GUIDELINES.md` (không leak memory, không alloc mới trên hot-path) + thêm/sửa unit test.
4. Chạy `powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module <Module>` đến khi PASS, rồi hỏi tôi trước khi chạy `-Tier PR` và commit.
```

---

### Prompt 1 — Nhịp 1: Chốt Thiết Kế (`/grill-me` → `/plan`)

#### 1A. Dán để `/grill-me` (Mở Session mới)
```text
/grill-me
Tôi muốn làm: <Feature hoặc M# trong Docs/ROADMAP.md>.
Ý tưởng nhanh: <2–4 dòng mục tiêu và điều KHÔNG làm>.

Dùng `Tools/Agent/je-query.py` khảo sát nhanh module/contract liên quan, rồi phỏng vấn tôi để khóa quyết định trước khi thiết kế.

Tập trung chốt 5 trục theo `Docs/Architecture/DESIGN-GUIDELINES.md`:
1. Layer & DAG: thuộc module nào, có thêm cạnh mới trong `Scripts/Build/JetEngineModules.psd1` hay đổi format/contract cần ADR không?
2. Ownership & Lifecycle: single owner, thứ tự teardown, atomic rollback khi init/load lỗi.
3. Memory & Budget: cap tối đa (pool/queue/cache) theo `Docs/Validation/resource-budgets.md` và xử lý khi chạm cap.
4. Threading & Hot-Path: main thread vs worker, zero-alloc per-frame, GPU fence retirement.
5. Scope & Platform: Windows only hay Win64 + Android, tiêu chí Done/smoke check.

Hỏi ngắn gọn từng lượt, luôn kèm phương án khuyến nghị + lý do. Dừng khi đã chốt hết để tôi chạy `/plan`.
```

#### 1B. Dán tiếp trong cùng Session để `/plan` & tạo tài liệu
> *(Nếu là Tier L / đổi DAG hoặc format, giữ dòng `[CÔNG TẮC TIER L]`; nếu Tier M thì xóa dòng đó đi.)*

```text
/plan
Dựa trên các quyết định vừa chốt cho `<Feature>`:

1. Tạo nhánh `<branch>` từ nhánh gốc (nếu chưa có).
2. [CÔNG TẮC TIER L] Viết 1 ADR ngắn (<=1 trang) tại `Docs/Architecture/Decisions/NNNN-<slug>.md` (`Status: Proposed`) và đồng bộ `Docs/Architecture/Decisions/README.md`.
3. Viết 1 Design Note gọn (1–2 trang) tại `Docs/Designs/<slug>.md` theo template mục 3.1, bám `Docs/Architecture/DESIGN-GUIDELINES.md` và chia thành 2–4 Vertical Slices độc lập (mỗi slice ghi rõ: file dự kiến sửa gồm cả `Public/` nếu có, test đi kèm, lệnh `Verify.ps1 -Tier Fast -Module <Module>`).
4. Chưa viết code C++. Tóm tắt để tôi duyệt rồi commit tài liệu.
```

---

### Prompt 2 — Nhịp 2: Code Vertical Slice `<k>`

> Gắn `/boost` ở dòng đầu cho slice lõi khó (shader, `FilamentBackend`, concurrency, binary format). Nếu hội thoại dài giữa 2 slice, chạy `/compact` hoặc mở session mới (AI chỉ cần đọc lại Design Note).

```text
Thực hiện **Slice <k>** trong `Docs/Designs/<slug>.md` trên nhánh `<branch>` (tham chiếu `<ADR-NNNN>` nếu có).

Quy tắc:
- Tuân thủ Query-First (`Tools/Agent/je-query.py`), `AGENTS.md` và checklist Memory/Hot-Path của `Docs/Architecture/DESIGN-GUIDELINES.md`.
- Chỉ làm đúng phạm vi Slice <k> (gồm `Public/` nếu slice yêu cầu, `Private/`, và unit/contract test cho happy path + rollback + capacity cap). Không refactor ngoài phạm vi.
- Chạy `powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module <Module>` đến khi PASS (báo cáo trung thực).
- Tóm tắt file đã đổi + kết quả test và chờ tôi xác nhận để commit Slice <k>.
```

---

### Prompt 3 — Nhịp 3: Review Độc Lập & Ship

#### 3A. Mở **Session mới hoàn toàn** để review `git diff` không bị bias
> *(Có thể gắn `/boost` ở dòng đầu nếu chạm sâu Render/Core/Memory.)*

```text
Đóng vai Senior C++ Game Engine Reviewer, review độc lập toàn bộ thay đổi của `<Feature>` (`git diff <base>...HEAD`), đối chiếu `Docs/Designs/<slug>.md`, `AGENTS.md` và `Docs/Architecture/DESIGN-GUIDELINES.md`.

Soi theo đúng 5 tầng ưu tiên:
1. Boundaries: DAG (`JetEngineModules.psd1`), rò Filament/Vulkan/Win32/NDK ra `Public/`, `Core` thuần STL, include chéo `Private/`.
2. Memory Safety: single owner, RAII/no cycle, atomic failure rollback, GPU fence / worker cancel retirement, bounded capacity.
3. Performance & Hot-Path: heap alloc ẩn mỗi frame, `virtual`/pointer-chasing trong inner loop, blocking I/O hoặc `WaitIdle`.
4. SOLID & Patterns: God interface, pattern thừa, singleton ẩn.
5. Tests & Hygiene: thiếu error-path test, sai tọa độ RH/column-major, file rác/generated.

Phân loại: **Blocker** / **Should Fix** / **Nit** kèm file & dòng code. Chưa sửa code cho đến khi tôi chọn mục cần sửa.
```

#### 3B. Dán tiếp trong cùng Session sau khi sửa xong Blocker / Should Fix
> *(Đổi `-Tier PR` thành `-Tier Release` nếu là Tier L / chạm Render, Platform, Android hoặc Milestone.)*

```text
Hoàn tất kiểm chứng và đóng `<Feature>` trên nhánh `<branch>`:

1. Chạy `powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier PR` (hoặc `-Tier Release` cho Tier L) và báo cáo trung thực từng mục.
2. Đồng bộ tài liệu:
   - Cập nhật 3–5 dòng trong `Docs/Architecture/CAPABILITY-MAP.md`.
   - Đánh dấu `Docs/Designs/<slug>.md` thành `Status: Shipped`.
   - Cập nhật `Docs/ROADMAP.md` / `Docs/Validation/resource-budgets.md` / `Docs/Guides/authoring.md` (chỉ file nào liên quan).
3. Kiểm tra `git status` sạch (chỉ chứa file thuộc tính năng, không dính generated output hay `.claude/`) và đề xuất commit để tôi duyệt.
```

---

## 3. Bộ Template Editable

### 3.1. Design Note Template (`Docs/Designs/<slug>.md`)

```markdown
# Design Note: <Feature Name>

- **Status**: Draft | Active | Shipped
- **Date**: YYYY-MM-DD
- **Owning Module(s) & Layer**: e.g. `RenderCore` (L3), `FilamentBackend` (L3)
- **Related ADRs / Contracts**: e.g. ADR-0031, `Docs/Architecture/Contracts/rendering.md`

## 1. Goal & Non-Goals
- **Goal**: <2–3 gạch đầu dòng rõ kết quả đầu ra>
- **Non-Goals**: <1–3 gạch đầu dòng chống phình scope>

## 2. Boundaries, Ownership & Teardown (Priority 1 & 2)
- **DAG**: Xác nhận không thêm cạnh cấm trong `Scripts/Build/JetEngineModules.psd1`.
- **Ownership**: <Single owner của state/pool/GPU resource; quy tắc borrow/invalidation>.
- **Teardown & Rollback**: <Thứ tự shutdown và rollback nguyên tử khi init/load lỗi>.

## 3. Public API & Format Changes (Priority 4 & 5)
- **Public headers**: <Types/handles/narrow interfaces; không lộ Filament/Vulkan/Win32/NDK>.
- **Schema / Cooked format**: <Không đổi | mô tả ngắn>.
- **Patterns**: <Plain structs + free functions | chỉ ghi tên pattern nếu thật sự cần>.

## 4. Memory, Threading, Hot-Path & Budgets (Priority 2 & 3)
- **Caps**: <Cap cứng cho pool/queue/cache theo `Docs/Validation/resource-budgets.md`; lỗi trả về khi đầy>.
- **Threading & Retirement**: <Main vs worker; worker cancel / GPU fence trước khi free>.
- **Hot-Path**: <Zero per-frame alloc, contiguous layout, không `virtual` trong inner loop, không `WaitIdle`>.

## 5. Vertical Slices & Verification
- **Slice 1**: <Mô tả> — Files: `<...>` — Verify: `Scripts/Verify.ps1 -Tier Fast -Module <Mod>`
- **Slice 2**: <Mô tả> — Files: `<...>` — Verify: `Scripts/Verify.ps1 -Tier Fast -Module <Mod>`
- **Final Gate**: `Scripts/Verify.ps1 -Tier PR` *(hoặc `-Tier Release`)* + <smoke check>.
```

---

### 3.2. ADR 1-Page Template (`Docs/Architecture/Decisions/NNNN-<slug>.md`)

> Lưu ý: `Tests/Documentation/test_adr_status.py` chỉ chấp nhận `Status: Proposed` hoặc `Accepted` (không dùng `Draft`) và phải khớp dòng trong [Decisions/README.md](../Architecture/Decisions/README.md).

```markdown
# NNNN: <Tiêu đề ngắn gọn>

- Status: Proposed
- Date: YYYY-MM-DD
- Decision owners: Repository owner; <owning modules>
- Scope: <1–2 câu về ranh giới/hợp đồng/format thay đổi>
- Supersedes: none
- Superseded by: none

## Context
<3–5 dòng nêu vấn đề kiến trúc và lý do không xử lý được trong ranh giới hiện tại.>

## Decision
<Quy tắc/ranh giới/hợp đồng mới — ngắn gọn, kiểm chứng được.>

## Consequences
- **Positive**: <lợi ích rõ ràng>
- **Trade-offs / Risks**: <chi phí & cách giảm thiểu>
- **Verification**: <gate / test / smoke check bảo vệ quyết định này>
```

---

### 3.3. Checklist chốt hạ trước khi Merge (8 điểm)

- [ ] **Boundaries**: `verify-architecture` PASS (DAG chuẩn, không rò Filament/Vulkan/Win32/NDK ra `Public/`, `Core` thuần STL).
- [ ] **Memory**: Single owner, RAII/no cycle, atomic rollback, GPU fence / worker cancel retirement.
- [ ] **Budgets**: Mọi pool/queue/cache đều có cap cứng và có test chạm cap.
- [ ] **Hot-Path**: Không heap alloc ẩn mỗi frame, không `WaitIdle`, không `virtual` trong inner loop.
- [ ] **No Patternitis**: Interface hẹp, không singleton ẩn, không trừu tượng thừa.
- [ ] **Verify thật**: `-Tier PR` (hoặc `-Tier Release` cho Tier L) PASS, không ngụy tạo kết quả.
- [ ] **Docs khớp**: Đã cập nhật `CAPABILITY-MAP.md` (3–5 dòng) & mark Design Note `Shipped`.
- [ ] **Git sạch**: Chỉ stage file thuộc tính năng, không dính generated output.

---

## 4. Mẹo dùng Slash Command & Tiết kiệm Token

| Lệnh | Khi nào dùng |
| :--- | :--- |
| `/boost` | Chỉ gắn cho **slice lõi khó** (backend/shader/concurrency) hoặc **Prompt 3A** (review sâu). |
| `/compact` | Giữa 2 slice nếu muốn tiếp tục cùng session mà context đã dài. |
| `/teamwork` | Chỉ cho Tier L khi có 2+ mảng hoàn toàn độc lập không sửa chồng file. |
| `/goal` | Chỉ khi spec đã rõ 100% và cần chạy lặp dài tự động (migrate hàng loạt fixture/test). |
| `/learn` | Chỉ chạy sau Prompt 3B nếu vừa rút ra quy ước/bẫy kỹ thuật mới muốn agent nhớ lâu dài. |

## Tài liệu liên quan

- [AGENTS.md](../../AGENTS.md) — Luật agent, Query-First & 5 thứ tự ưu tiên thiết kế
- [DESIGN-GUIDELINES.md](../Architecture/DESIGN-GUIDELINES.md) — Checklist chi tiết Memory, Performance, SOLID & Patterns
- [Designs/README.md](../Designs/README.md) — Quy tắc Design Note & ADR
- [BUILD.md](../Build/BUILD.md) — Chi tiết 3 tầng verify (`Fast`, `PR`, `Release`)
- [milestone-workflow.md](milestone-workflow.md) — Bản ghi chú cũ chuyên cho roadmap M7–M12 (có thể gộp bỏ khi bạn quen dùng file này)
