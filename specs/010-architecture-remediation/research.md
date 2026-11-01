# Research decisions for architecture remediation

Date: 2026-10-31. Source: review and current checkout at `9448e77`. ADR0012–0018 and the Constitution amendment were subsequently accepted on2026-10-31. The reasoning below is retained; acceptance is recorded separately and no new device result is claimed.

## R1 Repair existing promises before new mechanisms

Decision: Wait-before-pipeline-destroy and reject duplicate registration by any existing owner binding are corrective patches under current promises. Keep these independent of new retirement/domain contracts. Rationale: delaying short repairs for a redesign increases exposure. Alternative rejected: require every new ADR before any fix. Public signature/fallback changes and new lifecycle authority remain acceptance-gated.

## R2 Correct the input premise

Inspection: `AndroidInput.cpp:477` in the pinned foundation handles `touchscreen || mouse` and sets MOUSE_1 for DOWN/UP. Earlier closure/review prose was incorrect. `OS/Interfaces/IInput.h` exposes current/previous polls and character input, not a complete timestamped contact/event stream. Host hasPointer remains true. Decision: correct evidence and design normalized events. Alternatives rejected: infer missing transitions from two polls; include private TouchInput/InputCommon headers.

## R3 Foundation feasibility is a deliverable

Decision: ADR0014 selects the private public-interface boundary, but a maintained upstream/fork revision with actual Windows/Android producers must be selected/proved before pin or producer integration. No commit hash is invented. The spike records provenance/license, native builds and event/cancel/baseline/overflow traces. If no suitable revision is available, reopen the decision; synthetic data/private includes are not substitutes. This is a concrete execution gate, not a claim that current source already supports the API.

## R4 Object authority and identity are separate

Decision: restricted access/close epoch (0012) and 16-byte domain identity (0013) can be reviewed independently. An explicitly documented identifier-only atomic dispenser creates domains; no ambient resolver/ownership graph. World and EntityId remain unchanged. Alternatives rejected: table addresses, resettable issuers and unneeded World:Object stage3. Reject new occupancy creation during destruction; finite object count does not bound arbitrary destructor CPU time.

## R5 Ownership precedes content streaming

Decision: ADR0015 separates CPU invalidation and native retirement and removes fixed SceneSrt semantics. Existing scene constants and textured indexed content are concrete binding consumers. Batch capacity does not cap total scene size. Alternatives rejected: WaitIdle per resource, native descriptors in gameplay and full render graph before multiple passes exist.

## R6 Android packaged bytes need explicit authority

Inspection: the private host includes `Common_3/Utilities/Interfaces/IFileSystem.h`, but Constitution II limits its role to lifecycle adaptation. Decision: narrow amendment before the new cooked-byte role. Asset owns the byte-source interface; host implements it using APK-aware foundation IO and request-local streams. Worker reads require native thread-safety proof; completions apply on owner thread. Alternatives rejected: Forge dependency in Asset, std filesystem APK paths, extraction loophole and silently adding a Platform boundary.

## R7 Specific content before a general service

Decision: version1 static indexed mesh, RGBA8 texture, fixed unlit material variants. AssetId is authored UUID, ContentKey identifies derived bytes, residency is runtime/device scoped. Sandbox and ContentValidation consume specific typed decode/load contracts before extracting registry/cache machinery. Alternatives rejected: reflection/packages, arbitrary materials, distributed cache or generic jobs without demonstrated consumers.

## R8 Metadata has two existing consumers

Decision: a PSD1 common catalog suits existing PowerShell Windows/Android generators; keep native tools and platform overlays. Test inventory/report schema expose omissions and stale artifacts. Compiler extraction requires supported-toolchain preflight. Alternatives rejected: module-name blacklists indefinitely or a whole new build system.

## R9 Numerical failures belong to their owner

Decision:0018 keeps time policy in EngineRuntime and checked view construction in RenderCore. Preserve valid reverse-Z/scale and finite-negative clamp semantics. Rejected alternatives: ban zero scale globally, silently return identity or permit NaN in Release.

## R10 P2 is measured and decision gated

Decision: internal World optimization preserves public contracts; jobs/publication/fixed-step/trace-retention changes get focused new ADRs only when consumer scope is established. Reference hardware and sustained Android budgets are selected before closure. No arbitrary 100k entity or universal60FPS requirement is assumed approved.

## Historical planning checks before implementation

The original governance sync changed no production/public-format/foundation pin.
Actual acceptance was synchronized in Constitution4.0.0 and seven ADRs. Current
implementation/native results and open capability/device obligations are in
closure.md. `.specify/extensions.yml` is absent. Technical choices use project
source/constraints rather than an unverified dependency upgrade recommendation.

## Follow-up implementation clarifications

The requester authorized all seven analysis corrections after accepting the ADRs. manifest-consumers.md enumerates resolver consumers and atomic graph migration; contracts/asset-session-lifecycle.md adds real runtime ownership/scope integration; p1-resource-budgets.md sets admission caps before streaming; NV1 and EO1 fix numeric/error oracles; contribution-policy.md requires documentation with each source change. These are operational details of accepted policies, not a source implementation or a new module-boundary exception.

## T044 feasibility checkpoint (2026-10-31)

The unchanged production pin is 7443530ef7e888771f307de74b7872becfd64450,
from ConfettiFX/The-Forge, Apache-2.0 (root LICENSE and existing source/third-party notices retained; no root NOTICE exists).
Its public Common_3/OS/Interfaces/IInput.h exports current/previous polls,
custom bindings, gamepad callbacks/effects and character input. It does not
export ordered keyboard/pointer event subscription/drain, contact activation
identity/Cancel or an interruption/baseline API. AndroidInput's internal event
source does handle touchscreen OR mouse; the earlier mouse-only premise is
corrected in feature009 and the review. Internal/native callbacks are not an
authorized replacement for a public maintained source interface.

The local cached origin/master is a00d6d301b9fd01a1edc99f7c4e38996ce1bee0b
(2025-07-03); it is not asserted to be the current remote head. No new download,
pin change or source modification inside the pinned submodule was performed.
No exact maintained event-capable candidate with PC/Android producer proof has
been established. T044 therefore remains open. A separate foundation branch
could add the narrow public interface under the accepted ADR0014; its actual
revision, license/provenance and producer tests must be reviewed/proved before
T046 repins JetEngine. The existing design approval is not being requested again.

### Historical rejected foundation experiment (not the selected implementation)

The separate local foundation repository is
`D:/working/prj/GameEngineNative/ForgeInputFoundation`, branch
`codex/010-input-events`, exact candidate
`4e36a24e87814e76b9801b01c8713e557bd88c75`, based on the original7443530 pin.
This is a maintained local extension, not a claim about current upstream master.
The root Apache-2.0 LICENSE is unchanged (SHA256
`D4E69BC747389E82BAA5CED87B78D48C81744E15BF6D1A040286D512A122CA35`);
existing source and third-party notices are unchanged. All math and graphics
source bytes remain unchanged. No JetEngine source was added to the submodule.

Public IInput includes IInputEvents: exclusive token lease begin/drain/end,
physical-name lookup, capability report,256 ordered events,8 contact slots,
activation IDs, source/observation times and epoch-start baseline. Transport
capacity, contact capacity and timestamp regression report loss and invalidate
the incomplete epoch. Storage is fixed and callback-free. Unsupported platforms
advertise no channels and refuse subscription.

WindowsInput and WindowsWindow compile with MSVC v142/C++14; actual queued Win32
messages reach the production translator and retain key/mouse Down+Up. Removing
that forwarding fails the same assertions. These are scoped source tests,
not claims of desktop user/focus acceptance. Windows reports monotonic QPC
observation time and explicitly lacks source timestamp precision.

AndroidInput and AndroidWindow compile with NDK r21e. The ARM64 standalone
native activity ran on the selected MuMu instance. An OS injector sends through
InputDispatcher/AInputQueue, not through the foundation transport. Actual source
traces prove two independent contacts, lift/recontact with new activation,
Cancel-all, keyboard edges and opaque-activity pause/resume. A disconnected-source
control still receives native events and produces no translated events. The
shared transport cases also execute as ARM64 ELF on MuMu. Android carries native
event time plus a separate CLOCK_MONOTONIC observation time. A complete held-state
baseline cannot be queried on focus regain here: capability/packet explicitly
report that absence and require neutral/new observed transitions.

The minimal native harness lacks the optional Java gamepad bridge; gamepad is
not an advertised event channel. MuMu Home on its per-app virtual display did
not background the activity and remains Inconclusive. Engine commitment, consumer
correlation, full host/package/surface regressions and T055 acceptance are still
separate obligations. Evidence and hashes are in
`Saved/Validation/010-foundation-candidate/`, including positive, lifecycle,
disconnected-source logs and provenance.json.

For reproducibility without publishing a new remote, the reviewed commit is
stored as an incremental Git source bundle outside the submodule:
`Engine/Foundation/Revisions/010-input-events.bundle` (SHA256
`8D9E23366D079287DAAB3315D8E32681CCD7DB9F78A206D39FE409815552803A`).
FoundationRevision.psd1 locks base/candidate/license/bundle. The restore script
verified the bundle against the existing base and materialized the exact clean
candidate in an independent fresh repository. It refuses user changes and
checks source long-path handling. T046 now proceeds with that concrete candidate;
no remote publication or repeated design approval is required.

## Selected no-fork input acquisition (ADR0019)

The owner rejected a fork and explicitly accepted private NativeInputAdapter.
Verified upstream HEAD cd5046893faba2dc7869243873bf01f02a6f0df9 still has the same
polling-only IInput interface. The original upstream 7443530 revision is retained.
setCustomMessageProcessor has no producer invocation in these platform sources;
private TouchInput/InputCommon callbacks are not a supported alternative.

Windows uses owner-thread SetWindowSubclass/DefSubclassProc and scan-code
translation, with Win32 current-state reconciliation at activation. Android
retains android_app in a thin entry delegating through public RUN_APPLICATION_MAIN,
then chains public native-app-glue callbacks during IApp::Init. It never reads or
finishes the input queue independently, owns userData, casts Activity.instance,
or copies a private Forge host implementation. Android baseline capability is
absent and new Down establishes neutral post-interruption state. Bounded native
collection preserves 256 transitions and ten contact activations. Native tests
and real source/commitment/consumer evidence are rerun against this producer;
historical fork passes cannot certify it. The bundle/restore lock was removed
from authored source and both manifests/submodule restored to upstream7443530.

Windows physical-key refinement (ADR0020): register only the previously unowned
keyboard collection for the borrowed HWND, inspect ownership before acquisition,
copy RAWKEYBOARD on WM_INPUT and suppress legacy-key duplicates. The Forge's
mouse registration is unchanged. Teardown never removes a newer keyboard owner.
Actual native traces showed the desktop text utility rewriting injected W into
VK_PACKET before raw delivery; the OS production harness uses Space for keyboard
focus/release and a mouse drag for game-effect correlation. It does not disable
or mutate the user's input utility. This does not claim IME text support.
