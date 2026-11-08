# Feature 014 closure

Status: Closed on 2026-11-08 for the explicitly agreed Windows + MuMu scope.
Owner: repository maintainer / task requester. T001–T108 are complete; original
checkpoint results and acceptance limitations remain scoped evidence.

The owner accepted ADR-0027 on 2026-11-07. The specification's clarification,
FR-043 and SC-010 explicitly make Windows and Android on MuMu sufficient for this
feature; physical ARM64 verification is separate later work. This closure does
not change any predecessor approval or historical observation.

## Delivered behavior

GameFramework supplies project-extensible PlayComponent, counted immutable owner
binding and @root, checked refs/borrows, default/authored composition, finite
runtime add/remove, independent updates, failure containment and certified
Stop-before-Release cleanup. Scene attachment queues observable outcomes and
uses World's atomic checked TRS reparent. Mesh/camera adapters preserve the
technical rendering boundary, visibility/resource qualifiers and legacy lanes.

SceneFramework and WorldLevelTool supply Level-v3 pure codecs, charged prepared
configuration, explicit saved camera targets, cooking and guarded in-place
upgrade. Sandbox health and ContentValidation lifetime are independent real
project capabilities on two owner classes each. No new runtime module/edge,
World:Object stage 3, reflection/GC or additional Forge capability was introduced.

Supported user behavior is maintained in the [component contract](../../Docs/Architecture/Contracts/components.md)
and [authoring guide](../../Docs/Guides/component-authoring.md), rather than
in the historical planning descriptions.

## Acceptance and provenance

| Gate | Observed outcome / authoritative record |
| --- | --- |
| Complete applicable platform inventory | Passed: 18 Windows native selections (Debug/Release/Automation), 12 Android native selections (Debug/Release), one full fixture selection per platform; [32-cell matrix](evidence/platform-matrix.md) |
| Real application observations | Passed: both projects on Windows and selected MuMu, 100 ordered cycles each, four meshes/camera, explicit empty view, stream unload, actual host surface reload, fixed close watermark plus real packet/resource/fence drain and certified shutdown; [production](evidence/production.md) |
| Requirements and scenarios | All 44 FR, ten SC and 42 acceptance scenarios mapped to [traceability](evidence/traceability.md); [192 named source cases](evidence/native-cases.md) matched to actual logs with host-only/disabled instrumentation explicitly distinguished |
| Aligned layout and aggregate bounds | Passed on MSVC/Android clang; ComponentRecord 160 B, SceneMutationRecord 32 B, aligned requests below unchanged 4 MiB metadata ceiling; actual final census and shared pool/capture controls in [accounting](evidence/layout-accounting.md) |
| Runnable preparation and authoring | Passed with fresh isolated cache/fixtures, both real codec checkers, host cooker/migration, public headers and explicit Android build/native execution; [quickstart](evidence/quickstart.md) |
| Boundaries and compatibility | Passed documentation, foundation/module positive and negative controls, unchanged normative profile tables and public compile contracts; [governance](evidence/governance.md), [compatibility](evidence/compatibility.md) |

Original reports bind base revision, their exact dirty/native input fingerprints,
toolchain, resource-profile bytes, project/profile, compiled/cooked artifacts and
raw logs. The complete matrix remains at its original assessment-script snapshot.
The later APK-assessor-only correction changes two scripts, with a 709-input hash
comparison proving unchanged compiled source/content/build rules/profile. Its
new fixture, fresh build receipt/native and production supplements are identified
separately. No original report is relabeled as belonging to the final commit.

The final close probe waits for a fixed recorded submission after owner expiry;
it does not wait forever for the continuously advancing newest empty frame.
Native packet/retiring ownership must still drain and subsequent native shutdown
must succeed. The final four components belong to the surviving authored main;
zero total GPU allocation is not claimed while that main remains open.

## Retained attempts and exclusions

The original production-tooling Windows smoke remains Failed. Deliberate lagged
GPU regression failures, source-change-rejected matrix attempts, the full matrix
attempt with vocabulary failure, malformed Android receipt, old shutdown-assessor
namespace failure and pre-install package-assessor failure remain in their
original directories. Separate reassessment never overwrites those reports.

Actual Windows/MuMu submitted-frame and GPU observations are programmatic native
witnesses. Separate selected-app pixel captures were reviewed on MuMu. Initial
launcher/default-display captures and transport-warning bytes are retained as
non-acceptance observations; no manual Windows pixel inspection is claimed.

The selected emulator is `127.0.0.1:16768`, ADB server `5038`, ASUS_AI2201_A/API35,
with reported `x86_64,arm64-v8a,x86`, kernel `aarch64` and bridge `libnb.so`.
It does not establish physical ARM64, OS-native TERM/INIT, FPS/hitch, thermal,
battery, TSan/race-free or total-process heap peaks. Release native coverage is
separate from Debug-only native host probe selection. Root replacement,
cross-owner attachment, material sections/slots, editor/model import, save games,
networking and World:Object stage 3 remain outside this feature.

Historical obligations in [the feature register](../README.md) retain their
original Failed/Deferred/Inconclusive meanings. Generated outputs stay ignored.
Only this feature's ignored local selection is archived/removed after closure;
authored feature paths, reviewer checklist markers and original evidence remain.
