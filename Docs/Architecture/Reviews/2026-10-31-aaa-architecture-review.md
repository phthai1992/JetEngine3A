# JetEngine architecture review cho PC và Android

- Status: Review hoàn tất; các hướng thay đổi bên dưới là đề xuất, chưa được chấp nhận thành ADR.
- Scope: Kiến trúc repository, runtime, World, object model, rendering, build, verification và khả năng AI agent phát triển đúng.
- Owner: Repository owner quyết định phạm vi và chấp nhận ADR; vai trò engine architect thực hiện review.
- Last reviewed: 2026-10-31.
- Source revision: `9448e773944acf324af6b91caa8d32549e28cb99`, branch `009-input-path`.
- Product constraint: PC và Android đều là nền tảng chính, theo xác nhận của repository owner trong lượt review.
- Related authority: [Constitution](../../../.specify/memory/constitution.md), [dependency rules](../03-dependency-rules.md), [runtime layers](../09-runtime-layers.md), ADR-0006 đến ADR-0011.

JetEngine có nền móng phù hợp để tiếp tục phát triển: phân tách Engine, Framework và Project; backend containment; handle có generation; lifecycle có phase; render snapshot; và headless tests. Tuy nhiên, kiến trúc hiện tại mới chứng minh một prototype nhỏ. Nó chưa chứng minh khả năng vận hành workload AAA trên PC hoặc Android, và một số contract đang cho phép hành vi trái với chính invariant đã công bố.

Nên giữ các ranh giới lớn, sửa lỗi lifetime và quyền mutation trước, rồi xây một đường nội dung hoàn chỉnh có đo đạc. Không cần viết lại toàn bộ engine, đưa mọi entity vào object hierarchy, hay mang UObject, GC và reflection của Unreal vào project. Tiêu chí AAA ở đây phải là workload, ngân sách tài nguyên và quy trình sản xuất đo được; số module hoặc số test không thay thế được các bằng chứng đó.

Mục tiêu của review là xác định phần cần giữ, lỗi cần sửa và các quyết định cần mở trước khi mở rộng. Review không thay thế `specs/<feature>/tasks.md`, không sửa ADR hiện hành và không đặt một lộ trình mới có quyền cao hơn các spec.

## Kết quả kiểm chứng

Baseline Windows Debug được build thành công trong phiên đánh giá. Chạy lại chín bộ test cho kết quả 268/268; `SandboxPublicContractCompile` thoát với mã 0. Bốn gate kiến trúc và bài test GPU 20 chu kỳ resize/minimize/restore đã pass trong phiên đánh giá ban đầu; marker và scene giữ nguyên qua 21 surface generation.

Các probe bổ sung được biên dịch riêng ngoài repository và link vào các thư viện Debug hiện có. Chúng kiểm tra hành vi API, không sửa production source hoặc expectation của test hiện có:

```text
cross_table_alias=1
duplicate_registration_accepted=1; first_table_identity_overwritten=1
game_flush_outside_safe_point=1; object_destroyed=1
pipeline_destroy_before_idle=1
nan_dilation_tick_succeeded=1; world_time_is_nan=1; game_delta_is_nan=1
singular_view_has_nonfinite=1
vocabulary_bypass_exit=0
cross_module_private_include_exit=0
```

Probe GPU dùng device giả để quan sát thứ tự submit, destroy và wait; chưa phải là tái hiện crash trên GPU thật. Kiểm tra source backend cho thấy destroy đi thẳng xuống API native. Vì vậy nguy cơ lifetime là có căn cứ dù bài test resize hiện có vẫn pass.

Probe nằm tại `%TEMP%/JetEngineArchitectureReview20261031/`, gồm `probe.cpp`, `probe.vcxproj`, kết quả và hai fixture. Chúng phục vụ review tại máy này; regression tests bền vững cần được đưa vào owning module khi sửa lỗi.

Android có manifest và APK Debug/Release, nhưng lần review này không rebuild Android hoặc chạy trên thiết bị thật. Package validator hiện dừng trước khi hoàn tất kiểm tra APK do tham chiếu source đã xóa. `adb` không có trên PATH của shell review; điều này không chứng minh máy không có thiết bị.

## Các nguyên tắc nên giữ

1. Giữ chiều phụ thuộc `Project -> Framework -> Engine` và việc Project có thể được tháo khỏi engine.
2. Giữ ForgeBackend và FoundationHost làm adapter; không cho native GPU/window types lan vào gameplay.
3. Giữ entity storage tách khỏi object polymorphism. Handle không sở hữu tài nguyên là một lựa chọn hợp lý khi owner và lifetime được kiểm soát.
4. Giữ Renderer không duyệt World. Dữ liệu render phải được xuất ra representation riêng.
5. Giữ startup rollback, shutdown, surface recreation và headless test như các contract chính.
6. Giữ yêu cầu có consumer thực trước khi tạo hệ thống tổng quát. Khi cần job system hoặc component storage, phải chỉ ra consumer và workload, thay vì chỉ thêm abstraction.
7. Giữ math convention và scalar persistence rõ ràng. Alias SIMD hiện tại không phải định dạng lưu file, networking hoặc ABI ổn định.

## Các phát hiện ưu tiên

P1 nghĩa là cần xử lý trước milestone mở rộng tiếp theo hoặc trước khi công bố tính năng được hỗ trợ. P2 là trở ngại về scale, maintenance hoặc khả năng phát triển tiếp. Phân loại dưới đây tách lỗi hiện tại khỏi khoảng trống thiết kế; không có kết luận P0.

### R01 P1 Pipeline bị hủy trước khi GPU hoàn tất

**Loại: lỗi lifetime hiện tại, thứ tự đã được probe xác nhận.**

Trong [EngineRuntime.cpp](../../../Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp), dòng 358 gọi `sceneRenderer_.UnloadSurface()` trước `graphics_.WaitIdle()` ở dòng 361. [SceneRenderer.cpp](../../../Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp), dòng 99, hủy pipeline ngay. [ForgeGraphicsDevice.cpp](../../../Engine/Source/Runtime/ForgeBackend/Private/ForgeGraphicsDevice.cpp), dòng 400, gọi native removal ngay, không có retirement queue.

Một frame đã submit vẫn có thể tham chiếu pipeline khi resize hoặc surface recreation tới. Backend Vulkan của foundation gọi thẳng `vkDestroyPipeline`; [Vulkan yêu cầu các submitted command dùng pipeline đã thực thi xong](https://docs.vulkan.org/refpages/latest/refpages/source/vkDestroyPipeline.html). Không có wait trước `pApp->Unload()` trong nhánh reload Windows đã kiểm tra.

Sửa gần nhất là hoàn tất GPU work trước khi giải phóng renderer resources trên đường unload. Thiết kế dài hạn cần phân biệt invalidation của handle trên CPU với việc giải phóng native allocation: tài nguyên được retire sau fence hoặc submission serial cuối cùng sử dụng nó. Không thêm `WaitIdle` vào mọi lần destroy trong đường streaming.

**Nghiệm thu:** device giả giữ trạng thái in-flight và làm test fail nếu destroy quá sớm; Vulkan validation trên Android thật không báo lỗi khi resize/recreate/shutdown dưới tải GPU. Phải kiểm tra cả đường wait thất bại.

### R02 P1 Safe point là một lời hứa mà game có thể tự vượt qua

**Loại: thiếu enforcement của public contract, đã tái hiện từ `OnTick`.**

[IGameInstance.h](../../../Engine/Source/Runtime/EngineRuntime/Public/IGameInstance.h), dòng 39, trao `ObjectTable&` cho game. [ObjectTable.h](../../../Engine/Source/Runtime/ObjectRuntime/Public/ObjectTable.h) công khai `SafePointScope`, `DestroyImmediate` và `FlushPendingDestroy`. Trong [ObjectTable.cpp](../../../Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp), dòng 246, flush không kiểm tra safe point.

Probe gọi `Destroy` rồi `FlushPendingDestroy` ngay trong `OnTick`: scope chưa mở nhưng object đã bị hủy. Người gọi còn có thể tự tạo `SafePointScope` để hợp thức hóa `DestroyImmediate`. Điều này không bảo vệ được borrow của consumer khác trong cùng phase.

Tách quyền sử dụng khỏi quyền áp dụng mutation. Game cần create/resolve/request-destroy; runtime cần apply/flush. Token hoặc scope cho quyền apply phải do sequencer phát hành, không để mọi consumer tự tạo. Registered objects cần registration lease hoặc owner binding có thể kiểm tra. World cần phân biệt read access, write access và structural commands khi bổ sung jobs.

**Nghiệm thu:** consumer game không thể compile lời gọi flush hoặc tự cấp apply token; phase/thread misuse bị phát hiện ở development build; destructor reentrancy có test. Thay public capability là thay đổi cần ADR được chấp nhận.

### R03 P1 Identity và đăng ký object chưa bảo vệ đủ domain

**Loại: một lỗi đăng ký hiện tại và một giới hạn thiết kế có chủ đích.**

[ObjectTable.cpp](../../../Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp), dòng 195, chỉ từ chối đăng ký lại nếu bảng đang gọi resolve ra chính object đó. Cùng một instance đăng ký được vào bảng A rồi B; khi B có slot khác, `object.id_` bị ghi đè còn A vẫn giữ instance. Probe đã xác nhận vi phạm lời hứa một instance có một identity.

[ObjectId.h](../../../Engine/Source/Runtime/ObjectRuntime/Public/ObjectId.h), dòng 19, chủ đích không mang table/session domain. Hai bảng có cùng occupancy cho ra ID bằng nhau, và ID từ A resolve được sang object của B. Trong mô hình một bảng mỗi session và không truyền ID ra ngoài, đây là giới hạn đã được ghi nhận, không phải một regression mới. Nhưng editor preview, nhiều session, async completion và cache sống qua session reset cần phân biệt domain.

Trước mắt từ chối object đã có registration còn hiệu lực, bất kể bảng nào gọi. Sau đó chốt một trong hai hướng: handle có registry/session generation, hoặc resolver/lease ràng buộc context đủ chặt để không thể mang raw ID qua domain. Runtime handle, asset identity và persistent identity phải là ba khái niệm riêng.

**Nghiệm thu:** duplicate registration qua hai bảng bị từ chối; stale completion từ session trước không resolve hoặc mutate session sau; có test table recreation và slot reuse. Widening handle hoặc đổi identity model cần superseding ADR.

### R04 P1 Android input chưa đạt tiêu chí một nền tảng chính

**Loại: lỗi và nghĩa vụ nghiệm thu đã ghi nhận, chưa đóng.**

`ForgeInputSource.h` (historical source; retrieve with `git show 324a936935b03d261d096c9eeebfad4785a353cf:Engine/Source/Programs/Launcher/Private/FoundationHost/ForgeInputSource.h`), dòng 201 trở đi, có `hasPointer` luôn true. [Closure 009](../../../specs/009-input-path/closure.md) ghi press/release ngắn giữa hai poll không đến được production path, và key-up lúc mất focus có thể bị bỏ lỡ.

**Đính chính khi lập kế hoạch cùng ngày:** nhận định ban đầu của review/closure rằng touch không cấp `MOUSE_1` là sai với pin hiện tại. `AndroidInput.cpp`, dòng 477, xử lý `touchscreen || mouse` và có gán `MOUSE_1` trên DOWN/UP. Đây là bằng chứng source, chưa phải bằng chứng chạy thiết bị. Vì `hasPointer` vẫn luôn true và interface hiện dùng không cung cấp contact/event stream đầy đủ, các yêu cầu contact lifetime, Cancel và delta khi chạm mới vẫn cần xử lý; không được dùng tiền đề sai để thiết kế adapter.

Android cần contact identity, phase down/move/up/cancel, tọa độ và timestamp; touch không nên phải giả làm chuột để game nhận đủ ngữ nghĩa. Giữ snapshot bất biến cho simulation, nhưng nguồn sự kiện phải đủ để tạo snapshot đó. Nếu cần raw relative mouse cho desktop hoặc IME/gamepad, thêm capability có phạm vi rõ thay vì nhồi vào một cursor chung.

**Nghiệm thu:** down/up/cancel, hai contact, lift rồi chạm lại, focus loss, surface recreation và tap nhanh đều có bằng chứng thiết bị. Snapshot được replay bằng cùng test expectations trên PC và Android; quy tắc gameplay vẫn nằm ở Project/Framework. Thay foundation boundary cần ADR tương ứng.

### R05 P1 Gate hiện tại chưa đủ để bảo đảm agent làm đúng

**Loại: lỗ hổng assurance đã kiểm chứng.**

[android-package-validation.ps1](../../../Tests/Integration/android-package-validation.ps1), dòng 74, đọc `Projects/Sandbox/Source/Sandbox/Private/TriangleRenderer.cpp` đã không còn tồn tại. Kiểm tra package Debug và Release đều dừng tại đây; chưa thể kết luận APK đạt hay không đạt yêu cầu package.

[verify-world-vocabulary.ps1](../../../Tests/Architecture/verify-world-vocabulary.ps1), dòng 179, bỏ qua nguyên dòng nếu thấy từ phủ định. Fixture `struct Camera final {}; // not owned by gameplay` pass dù có khai báo type bị cấm. Foundation gate cũng pass fixture include header `Private` của module khác. Foundation gate không phải checker toàn bộ dependency DAG; không nên suy diễn từ tên gate hoặc kết quả pass rằng mọi ranh giới module đều đã được kiểm tra.

Cần gate tổng hợp đăng ký đủ suite; kiểm tra dependency và private includes trên graph module đầy đủ; phân biệt comment với declaration. Tên/vocabulary chỉ hỗ trợ review, không thay thế kiểm tra semantic dependencies. Giữ các negative fixture để chứng minh rule thật sự bắt được lỗi.

**Nghiệm thu:** cả hai fixture trên bị từ chối bởi đúng checker có trách nhiệm; validator chạy tới bước inspect APK thật; suite mới không được biến mất khỏi matrix khi quên đăng ký.

### R06 P1 Thiếu contract của đường nội dung và streaming

**Loại: khoảng trống kiến trúc cần quyết định trước khi xây content workflow.**

`Asset`, `AssetCooker`, `ProjectTool` và `ShaderCompiler` chưa có implementation riêng của JetEngine. [SceneRenderer.cpp](../../../Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp), dòng 23 và 77, vẫn chứa tam giác và tên shader của Sandbox. Khoản nợ engine gọi tên project content được ghi nhận trong README Renderer.

Cần chốt source asset identity, dependency graph, versioned cooked format, import settings, cache key, platform variants và async loading state machine. CPU asset residency và GPU residency phải có owner khác nhau; device reset không được làm asset identity đổi nghĩa. Runtime không cần biết source DCC format hoặc gọi compiler khi chơi.

Một lát cắt nên gồm source mesh và texture, cook cho Windows/Android, load bằng AssetId, tạo render resource qua upload ticket, hiện placeholder khi chưa resident, và unload an toàn khi request bị hủy hoặc World đóng. Shared cache có ích cho thời gian iteration, nhưng chưa cần tự xây dịch vụ distributed cache. [DDC của Epic](https://dev.epicgames.com/documentation/en-us/unreal-engine/using-derived-data-cache-in-unreal-engine) là tham khảo về derived data tái tạo được, không phải format hay hệ thống phải port.

**Nghiệm thu:** game thứ hai dùng cùng engine binary/module sources mà không sửa Renderer hoặc Launcher implementation; sửa một source asset chỉ rebuild dependency cần thiết; cook lặp lại có nội dung deterministic; load failure và cancellation không để leak hoặc callback vào World đã đóng.

### R07 P2 GraphicsRHI còn chứa ngữ nghĩa của demo

**Loại: trở ngại mở rộng abstraction.**

[ForgeGraphicsDevice.cpp](../../../Engine/Source/Runtime/ForgeBackend/Private/ForgeGraphicsDevice.cpp), dòng 34, định nghĩa `SceneSrt`/`gSceneConstants`; dòng 327 và 380 áp layout đó cho buffer/pipeline. Dòng 359 chuyển mọi attribute khác location 0 thành color. [ICommandList.h](../../../Engine/Source/Runtime/GraphicsRHI/Public/ICommandList.h), dòng 38, chỉ bind một constant buffer không có binding slot/layout.

API trông tổng quát nhưng backend đang biết một layout render scene cụ thể. Chưa có contract texture, sampler, index buffer, resource view, descriptor layout, copy/upload hoặc resource states cho nhiều pass. Thêm material hiện tại sẽ gây sửa đồng thời nhiều layer.

RHI nên sở hữu resource và command primitives, capability query, binding layout, synchronization và validation. RenderCore/Renderer sở hữu material và scene layout. Có thể thêm incrementally với consumer mesh+material và upload; không cần bọc toàn bộ API Forge ngay.

**Nghiệm thu:** hai shader layout khác nhau chạy được mà không chỉnh code dịch backend; indexed mesh có texture và offscreen target dùng cùng resource contract; invalid binding có diagnostic thay vì âm thầm no-op.

### R08 P2 Giới hạn upload đang trở thành giới hạn scene

**Loại: quyết định hợp lý cho demo nhưng không thể giữ cho workload lớn.**

[RenderScene.h](../../../Engine/Source/Runtime/RenderCore/Public/RenderScene.h), dòng 44, đặt `kMaxItems = 128` để vừa uniform buffer; builder bỏ mọi item sau đó. Renderer chỉ có một view và một draw instanced cho cùng geometry. EngineRuntime ghi drop count dưới dạng diagnostic, vốn không tồn tại trong Release.

Số object trong scene không nên bị ràng buộc bởi một uniform upload. Tách persistent render proxies, per-frame visible lists và upload batches; thêm bounds, mesh/material handle và view descriptions. Một trường hợp đơn giản có thể dùng batch upload mà chưa cần GPU-driven rendering.

Snapshot hiện tại có giá trị vì chứa dữ liệu không trỏ ngược World. Tuy nhiên cùng một vector được ghi lại mỗi frame và contract chỉ cho đọc trong frame đó. Đưa render sang thread khác cần publish/acquire/release, backpressure và lifetime tài nguyên được tham chiếu; không thể chỉ thêm thread vì struct chứa value types.

**Nghiệm thu:** scene vượt 128 item không mất nội dung vì upload cap; render chậm hơn simulation vài frame không đọc snapshot đang bị ghi đè; resource retirement gắn với frame lease cuối cùng. Cần workload nhiều view, chẳng hạn shadow map hoặc reflection view, trước khi khóa API view lâu dài.

### R09 P2 World có chi phí tăng theo lịch sử và batch hủy bậc hai

**Loại: hạn chế thuật toán quan sát trực tiếp từ source.**

[World.cpp](../../../Engine/Source/Runtime/World/Private/World.cpp), dòng 198 và 204, cấp hai scratch vector mỗi `UpdateTransforms`. Các pass duyệt `slots_.size()`, kể cả slot đã chết. Dirty transform tránh nhân lại ma trận nhưng không tránh toàn bộ traversal. Hai hàm ở dòng 155 và 172 đệ quy theo độ sâu hierarchy.

`FlushPendingRelease`, dòng 241 và 251, quét toàn bộ slots cho từng entity bị hủy: O(K × N), với N là high-water slot count và K là số pending release. Nếu cùng tăng, batch unload có thể thành O(N²). Đó là đường cần quan tâm cho streaming và teardown, không chỉ cho update bình thường.

Giữ scratch memory để tái sử dụng; dùng active/drawable iteration; bổ sung child adjacency hoặc xử lý detach theo batch; dùng traversal không phụ thuộc stack depth của scene. Chọn AoS/SoA/chunk storage sau benchmark. Không có căn cứ để yêu cầu chuyển ngay toàn bộ engine sang archetype ECS.

**Nghiệm thu:** benchmark clean frame, 1% dirty, all dirty, sparse high-water storage, deep hierarchy và mass unload. Báo allocation count, bytes/entity và p95/p99; doubling workload không làm mass unload tăng gần bốn lần do chính thuật toán này.

### R10 P2 Chưa có execution contract để mở rộng đa lõi

**Loại: khoảng trống thiết kế.**

[EngineRuntime.cpp](../../../Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp), dòng 149 đến 320, tuần tự chạy transition, game update, release, settle, extract và render. World và ObjectTable dùng frame thread. Đây là baseline dễ hiểu, nhưng không có read/write access declaration, task dependency, cancellation, completion ownership hoặc frame fence cho consumer tương lai.

Một danh sách phase chỉ trả lời thứ tự lớn. Cần thêm luật dữ liệu nào được đọc/ghi trong từng phase và khi nào structural commands được apply. Job scheduler chỉ được đưa vào khi có hai consumer thật, ví dụ asset decode/upload preparation và transform/visibility work. Bắt đầu bằng task graph nhỏ và main-thread apply; không cần tạo lại task system của một engine khác. [Tasks System của Epic](https://dev.epicgames.com/documentation/en-us/unreal-engine/tasks-systems-in-unreal-engine) là tham khảo về prerequisite DAG.

Fixed simulation timestep và presentation cadence phải là hai policy riêng khi physics hoặc replay có consumer. Fixed timestep không tự bảo đảm bitwise determinism giữa SSE và NEON. Replay cần ghi input theo simulation tick, random seeds, command ordering và mức determinism đã cam kết.

**Nghiệm thu:** tắt worker vẫn cho kết quả tương đương theo contract; hủy World đang có job không gây callback muộn; sanitizer hoặc công cụ race detection tương thích toolchain không báo data race trong workload đã chọn.

### R11 P2 Explicit destruction chưa có giới hạn công việc

**Loại: rủi ro latency có căn cứ từ contract.**

[ObjectTable.cpp](../../../Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp), dòng 259, xử lý cả các request destructor append vào cùng flush. Destructor của bảng ở dòng 37 re-scan đến khi không còn owned object và cho phép destructor tạo object mới. Header nói queue strictly shrinks, nhưng một destructor có thể vừa tạo object vừa yêu cầu hủy object đó; số occupancy trong cùng flush không bị chặn bởi queue đầu vào.

Không có GC không đồng nghĩa frame time được giới hạn. Phải chốt quy tắc creation/reentrancy trong release, shutdown state từ chối create mới, và cách xử lý destructor phát sinh work. Với streaming teardown lớn, có thể cần retirement nhiều frame sau khi logical identity đã invalid; dữ liệu mà destructor cần phải được giữ sống theo dependency order.

**Nghiệm thu:** finite destructor chains có chi phí đo được; self-replenishing work bị từ chối hoặc phát hiện; shutdown hữu hạn theo policy; leak diagnostics ghi owner/type/lifetime scope. Không chỉ kiểm tra zero live count cho riêng Sandbox.

### R12 P2 Numeric validation chưa giữ được trạng thái hợp lệ

**Loại: lỗi hiện tại đã tái hiện.**

[EngineRuntime.cpp](../../../Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp), dòng 416, chấp nhận NaN/Infinity trong time dilation. Tick chỉ kiểm tra raw delta; multiplication ở dòng 194 có thể tạo NaN/Infinity. Probe cho thấy Tick success và world time trở thành NaN.

[ViewMatrices.cpp](../../../Engine/Source/Runtime/RenderCore/Private/ViewMatrices.cpp), dòng 14, inverse một ma trận viewpoint singular mà không trả lỗi. Zero scale cho ra non-finite elements trong probe. Perspective chưa kiểm tra `near > 0` hoặc FOV nhỏ hơn pi; trả identity cho một số input lỗi làm consumer khó phân biệt view hợp lệ với fallback.

Validate ở boundary của giá trị có policy: reject dilation không hữu hạn và overflow của scaled delta; `TryMakeView` kiểm tra tính khả nghịch; reject projection parameters không hợp lệ, trả diagnostic và skip view. Không cấm zero scale cho mọi entity chỉ vì nó không hợp lệ với viewpoint.

**Nghiệm thu:** NaN, Infinity, overflow, zero-scale viewpoint, near không dương và FOV ngoài miền không làm frame/world state nhiễm giá trị không hữu hạn. Math convention trên SSE/NEON vẫn được giữ.

### R13 P2 Build graph và module policy bị lặp theo nền tảng

**Loại: chi phí maintenance và rủi ro sai lệch cho agent.**

[Windows manifest](../../../Scripts/Build/Windows/JetEngineBuild.psd1) và [Android manifest](../../../Scripts/Build/Android/JetEngineAndroidBuild.psd1) lặp source list, include paths và consumer dependencies. Nhiều runtime static library không tự mang một dependency graph hoàn chỉnh; consumer executable liệt kê các thư viện theo cách phẳng. Thêm một module buộc cập nhật nhiều nơi, và scanner có những blacklist chỉ biết tên module hiện có.

Nên có một catalog module chung với owner, Public/Private roots, dependencies, platform support, tests và capabilities; platform overlays chỉ chứa toolchain, native adapters, shader format và packaging. Catalog sinh build inputs và architecture checks. Không cần thay mọi thứ bằng một build system tự viết mới.

**Nghiệm thu:** thêm source/dependency chung chỉ khai báo một lần; undeclared include/private edge fail; từng public header compile độc lập và có consumer tối thiểu trên MSVC và NDK Clang; test inventory và execution report đối chiếu đủ target. Repository hiện không có cấu hình CI được version trong các file YAML/YML đã rà soát; một dịch vụ CI bên ngoài, nếu có, cần được nối với cùng entry point.

### R14 P2 Tài liệu có nhiều trạng thái mâu thuẫn

**Loại: vấn đề maintenance trực tiếp ảnh hưởng AI agent.**

[README gốc](../../../README.md), dòng 7, nói chưa có implementation/build. [Overview](../01-architecture-overview.md), dòng 83, vẫn đặt world lifetime ở Framework, trong khi module map và code đặt ở EngineRuntime. [World README](../../../Engine/Source/Runtime/World/README.md) vẫn ghi extraction chưa implemented. Sơ đồ overview và dependency rules vẽ `GraphicsRHI -> ForgeBackend` như compile dependency; thực tế ForgeBackend include và implement GraphicsRHI, còn Launcher chọn implementation.

Đây không chỉ là từ ngữ. Agent có thể đặt code sai owner hoặc mở sai dependency nếu đọc overview, rồi nhận kết quả gate pass vì gate không kiểm tra toàn graph. Tách rõ compile graph, runtime ownership và call/data flow; lifetime layering không nên bị dùng như một thứ tự compile tuyến tính phải liên tục có ngoại lệ.

Catalog module là nguồn sinh graph; ADR giữ lý do và trade-off. README ghi implemented scope ngắn và dẫn tới contract/tests. Đánh dấu task deferred, not-applicable và fulfilled-by-existing-behavior bằng trạng thái có cấu trúc thay vì chỉ một checkbox kèm đoạn giải thích dài. Chỉ rõ phần nào của ADR stage 3 chưa triển khai; không tự áp dụng `World : Object` vì ADR đã accepted.

**Nghiệm thu:** một agent chỉ đọc AGENTS, module catalog và owning contract xác định được đúng chỗ sửa và lệnh verify. Cross-document check bắt được việc World đổi owner hoặc dependency graph đổi chiều.

### R15 P2 Observability chưa phù hợp session dài và thiết bị mobile

**Loại: hạn chế implementation và khoảng trống đo lường.**

[RuntimeDiagnostic.cpp](../../../Engine/Source/Runtime/Core/Private/RuntimeDiagnostic.cpp), dòng 12, append event có strings vào vector. Runtime ghi nhiều event mỗi frame và đường chạy bình thường không drain recorder này. Session development dài sẽ tăng bộ nhớ theo thời gian. Release tắt runtime diagnostics nên một số signal, như dropped render items, mất đi hoàn toàn.

Cần bounded trace buffer hoặc streaming sink, event/type IDs, counters cho allocations, task/frame timings, resident bytes và retire queues. Full trace có thể bật có điều kiện; runtime counters quan trọng cần cơ chế sampling thích hợp cho shipping. Android cần thermal/frame-pacing telemetry và đo trên thiết bị, không chỉ số đo cold launch.

**Nghiệm thu:** chạy soak dài có trace vẫn giữ được memory budget; profiler overhead được đo; mỗi regression hiệu năng quy được về phase/asset/job thay vì chỉ thấy FPS giảm.

## Các thiết kế nhỏ cần chuẩn hóa

| Contract | Hướng chuẩn hóa | Kiểm chứng cần có |
|---|---|---|
| Borrow từ ObjectTable | Ràng buộc với context/phase; registered mode có lifetime lease; hạn chế raw mutable table access | Consumer misuse compile tests và debug epoch checks |
| Generation counters | Chốt overflow/slot retirement thống nhất; ObjectTable đã retire nhưng World và GPU registry chưa có cùng policy | Boundary tests qua test seam, không cần chạy hàng tỷ vòng |
| Math values | Giữ ADR-0006; kiểm tra initialization và miền số; không memcpy SIMD alias thành persistent data | Static analysis và cross-platform convention tests |
| Shader bindings | RenderCore định nghĩa layout; RHI nhận binding descriptions, không biết `SceneSrt` | Hai layout khác nhau và invalid-binding diagnostic |
| Graphics commands | Chốt invalid handle là error hay validation event; không im lặng dùng state bind từ trước | Negative command-stream tests |
| Time và input | Input events có timestamp; commit theo tick; presentation frame khác simulation tick | Replay cùng input stream ở cadence khác nhau |
| Asset và type identity | Stable AssetId/TypeId cho dữ liệu; ObjectId chỉ là runtime reference | Rename, migration, missing-type và version-compatibility tests |
| Result và error | Caller phân biệt unknown type, unavailable resource, cancelled và invalid input; layer sở hữu error domain của nó | Failure injection xác minh recovery, không chỉ return code |
| Registration và teardown | Giải phóng theo ownership scope; không để caller quên unregister thành UAF âm thầm | Partial initialization, owner-before-registration và repeated teardown tests |
| API compatibility | Static module boundaries trước; chưa cần hứa plugin ABI/hot reload | Public-header compile, dependency và serialized-schema compatibility gates |

## Kiến trúc đích đề xuất

Các tên dưới đây mô tả trách nhiệm. Module mới hoặc public contract mới chỉ được thêm qua ADR/spec có consumer thật.

```mermaid
flowchart TD
    Project[Project] --> Framework[Gameplay Framework]
    Project --> Session[Session contracts]
    Framework --> World[World public contracts]
    Session --> World
    Session --> Renderer[Renderer]
    World --> RenderCore[RenderCore data contracts]
    Renderer --> RenderCore
    Renderer --> RHI[GraphicsRHI contracts]
    Renderer --> Asset[Asset public contracts]
    Backend[ForgeBackend implementation] --> RHI
    Backend --> Forge[The Forge]
    Host[Launcher composition root] --> Session
    Host --> Backend
    Asset --> Core[Core and foundation capabilities]
    World --> Core
    RHI --> Core
```

Mũi tên biểu thị compile dependency; đồ thị này không mô tả thứ tự callback hoặc thời gian sống. FoundationHost vẫn là adapter private tại Launcher theo ADR hiện hành; hình lược bỏ edge host tới foundation để tập trung dependency runtime. Core vẫn giữ đúng math gateway đã được chấp nhận.

| Phạm vi lifetime | Owner đề xuất | Điều cần bảo đảm |
|---|---|---|
| Process và host | Composition root | Không chứa game rules; chọn service implementations rõ ràng |
| Session | EngineRuntime | Context identity, input/tick policy, service lifecycle và shutdown barrier |
| World | WorldContext | Structural commands, scene residency groups và job cancellation khi close |
| Object graph | Explicit owner scope trong session hoặc World | Logical invalidation và physical destruction có thứ tự |
| CPU asset data | Content service, ít nhất có thể sống qua World transition | Asset identity độc lập World và GPU device generation |
| GPU resource | Device/resource manager | Resource ownership, submission tracking và deferred physical release |
| Render snapshot | Frame packet pool | Publish/read/release lease; giữ asset/resource references cần thiết |
| Derived data | Cooker/cache | Disposable, versioned, tái tạo được từ source và settings |

Renderer nên tiến tới pass descriptions có input/output resources trước khi nhiều hiệu ứng dùng chung target. Từ đó có thể thêm render graph để tính lifetime, barriers, pass culling và transient reuse. [RDG của Epic](https://dev.epicgames.com/documentation/en-us/unreal-engine/render-dependency-graph-in-unreal-engine) minh họa các trách nhiệm này; không phải yêu cầu port RDG hoặc tạo ngay toàn bộ machinery của Unreal.

Framework cung cấp các facade có giá trị cho gameplay, không lặp lại toàn bộ storage của World bằng một object graph song song. Chỉ chọn general component model sau khi hai consumer ngoài built-ins chứng minh query/update/lifetime requirements. Physics và animation là candidate consumers; cần chúng thực sự tồn tại trước khi quyết định storage chung.

## Tiêu chí cho PC và Android

PC và Android dùng chung asset identity, gameplay contracts và capability semantics. Chúng không cần dùng cùng shader permutations, chất lượng render hoặc memory budget. Một tier phải dựa trên capability và ngân sách có thể đo, thay vì chỉ `#if ANDROID` hoặc tên GPU.

Các mức sau là đề xuất khởi đầu để mở spec performance, không phải thông số đã được owner duyệt hoặc benchmark đã đạt:

| Tiêu chí | PC | Android |
|---|---|---|
| Frame target | Chọn cấu hình tham chiếu và resolution; có thể bắt đầu 60 FPS, frame budget 16.67 ms | Chọn device tiers; 30 FPS là 33.33 ms, 60 FPS là 16.67 ms nếu tier đó cam kết |
| Timing | Đo CPU và GPU riêng, p95/p99, spikes và main-thread stalls | Như PC, thêm frame pacing và sustained thermal run |
| Memory | CPU resident/peak, VRAM resident/peak và transient overlap | CPU/GPU budget tính cả shared-memory pressure và OS headroom |
| Content | Import/cook/load/unload, missing asset và shader compilation cache | Platform texture/shader formats, package size và cold/warm IO |
| Lifecycle | Resize, minimize, device reset và long session | Home/resume, surface destruction/recreation, focus, interruption và process restart |
| Compatibility | MSVC và graphics validation của backend được hỗ trợ | NDK Clang, Vulkan validation khi khả dụng, GPU vendor/device matrix và native ARM64 math tests |

Workload suite phải có static scene lớn, một tập nhỏ chuyển động, all-dirty transforms, deep hierarchy, spawn/despawn burst, streaming traversal, GPU backlog và lifecycle events trong lúc load. Sweep 1k/10k/100k entity và trên 128 drawable là cách tìm đường cong scale; đó chưa phải tuyên bố mọi thiết bị phải đạt cùng số lượng. Khi có animation/physics/audio, thêm workload thật và budget của các hệ đó.

Thiết bị ARM64 thật là điều kiện đóng milestone có public/foundation changes theo sequencing rule hiện tại. Emulator hoặc APK build thành công không thay thế bằng chứng SSE/NEON, input và surface lifecycle trên thiết bị.

## Quy trình để AI agent phát triển nhanh và đúng

Mỗi feature cần một hồ sơ ngắn, đọc được bằng máy và bằng người: owning module, dependencies được phép, ADR liên quan, public API tác động, lifecycle scope, thread/phase access, failure/cancellation policy, test commands và acceptance evidence. Giữ phần lý do trong ADR; không buộc agent đọc lại hàng trăm dòng closure để biết một API đang implemented hay deferred.

Quy trình đề xuất:

1. Xác định consumer và invariant cần thay đổi; tìm owner từ catalog.
2. Chạy dependency/contract precheck. Nếu cần đổi boundary, soạn ADR với migration và removal strategy trước implementation.
3. Định nghĩa ví dụ dùng API tối thiểu và ví dụ misuse phải bị từ chối. Đối với bug, thêm test fail trước khi sửa.
4. Implement một lát cắt nhỏ với module tests; giữ capability nhỏ để agent không cần tự nhớ mọi phase rule.
5. Build native cả PC và Android khi public/foundation contract thay đổi; chạy đúng test inventory.
6. Chạy integration/lifecycle/device/performance gates theo phạm vi tác động. Automation chỉ báo passed khi có đúng bằng chứng được yêu cầu.
7. Cập nhật contract và feature status cùng change; giữ deferred và inconclusive là trạng thái không đạt.

Verification entry point chung nên xuất JSON gồm revision, configuration, platform, suite inventory, exit status, device identity/capabilities, artifact location, timing và lý do defer. Source analyzer và test runner nên là chương trình có cấu trúc; log tiếng Anh/Vietnamese phục vụ người đọc không nên là protocol duy nhất.

Phân tầng gate để iteration nhanh: local syntax/build và module tests; public/dependency contract gates; PC/Android native matrix; thiết bị thật; performance/soak. Không bắt mọi thay đổi comment chạy toàn bộ GPU matrix. Ngược lại, thay đổi lifetime hoặc GPU resource ownership không được đóng chỉ bằng headless tests.

## Thứ tự đề xuất để mở các spec tiếp theo

| Bước | Phạm vi | Điều kiện để đi tiếp |
|---|---|---|
| A | Sửa R01, R02, duplicate registration của R03, R12; sửa validator và đồng bộ các mô tả sai owner | Regression tests bắt được lỗi cũ; capability contract có ADR nếu thay đổi public API |
| B | Module catalog, test inventory và first-class Android input/device acceptance | Cùng rule được thực thi trên hai nền tảng; test-only success không che production gap |
| C | Asset identity, cooked schema và một đường mesh/material/texture; GPU retirement contract | Hai project dùng content path không sửa engine; async failure/cancellation được nghiệm thu |
| D | World benchmarks, job/access contracts, frame handoff và residency | Có số đo scale, memory, latency; worker và backlog tests pass |
| E | Render passes, visibility, lighting/shadows và device quality tiers | Workload render có nhiều pass, nhiều view và tài nguyên được quản lý theo budget |
| F | Gameplay facade, physics, animation, audio, tooling và các yêu cầu game thực tế | Consumer-driven design; component model hoặc schema extension có ADR riêng |

Networking, navigation, large-world coordinates, multiplayer prediction và editor UX cần spec nếu game mục tiêu sử dụng chúng. Chúng là những câu hỏi sản phẩm phải chốt trước các public contract có liên quan, không phải lý do để tạo tất cả module ngay bây giờ. Content tooling có thể bắt đầu bằng CLI và DCC integrations; không có yêu cầu phải xây một editor kiểu Unreal hay GC.

Điểm cần thống nhất trước đầu tư renderer cao cấp là game đại diện, dải thiết bị Android tối thiểu, resolution/frame target, memory limits và workload content. Những đầu vào đó quyết định mức scale phải chứng minh và giúp agent tránh tối ưu theo một mục tiêu AAA không đo được.

## Change history

- 2026-10-31: Review kiến trúc tại revision nêu trên; ghi nhận PC và Android cùng là nền tảng chính; bổ sung bằng chứng probe và các hướng thay đổi chưa được chấp nhận thành ADR. Chưa thay production implementation hoặc ADR hiện hành.
- 2026-10-31: Khi soạn kế hoạch 010, đối chiếu lại AndroidInput và đính chính tiền đề `MOUSE_1` trong R04; giữ nguyên các nghĩa vụ kiểm chứng thiết bị chưa đạt.

## Remediation approval and artifact correction

On2026-10-31 the repository owner accepted ADR0012–0018 and the Constitution II cooked-byte amendment, subsequently authorizing correction of the four HIGH/three MEDIUM artifact-analysis findings. Constitution4.0.0 records that approval and feature010 now specifies the complete consumer migration, real Asset/session lifecycle, early P1 caps, NV1/EO1 and atomic documentation contributions. This closes planning inconsistencies only; it does not claim the runtime defects R01–R15 or native/device acceptance have been implemented.
