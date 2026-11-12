# Accepted target contract: limits, lifetime proofs and validation

Status: Accepted target, 2026-11-12; governed by [ADR-0028](../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md).
The maintained [resource profile](../../../Docs/Validation/resource-budgets.md)
remains normative. New bounds below require compiler/accounting proof; these are
not measured fits and do not raise any existing pool ceiling.

## Admission bounds

| Domain | Accepted target bound / unchanged constraint |
| --- | --- |
| Sections and slots per sectioned mesh | 1..32 each; 33 rejects |
| Overrides per mesh node/component | 0..32 unique keys; used slots resolved completely |
| Model nodes | 1..63 plus one existing @root; explicit/OnCompose members share the 64/owner cap |
| Instance node overlays | 0..63 unique nodes; max32 material choices/node; byte budget can reject earlier |
| Retained definitions and copied mesh layouts | <=64 of each, bounded by catalog and shared plan bytes |
| Level claims for definitions | Existing <=16 population generations; no unbounded claim list |
| Desired logical choices / resident entries | <=64 each independently, global across legacy/new variants; hidden choices and old pinned entries may differ |
| GPU mesh/material/texture records | <=64 independently; duplicate identities share records |
| Scope+selection claims / pin records | <=64 each independently, not 64 per Level |
| Owners/components/types/commands | Existing 2048/8192/128/4096; roots and held future component credits count |
| Framework metadata / native requests | Existing 4 MiB / 8 MiB; max64 KiB per native object |
| ComponentRecord / SceneMutationRecord | Existing <=160 B / <=64 B |
| New StaticMeshComponent native target | <=4096 B fixed bounded storage; measured sizeof/alignof required |
| Shared plan/config storage | Existing unique 4 MiB; transient + retained definitions/layouts + pending maps/overlays + overhead |
| Preparation owners / application arena | Existing <=4 / 64-slot,64-KiB aggregate arena |
| Catalog / shader recipes | Existing <=64 files / <=2 recipes; model files count too |
| Payload/document/custom-data/resource pools | All existing per-profile and domain ceilings retained |

No maximum is a promise that every other maximum can be filled simultaneously.
All arithmetic includes alignment, copied keys/descriptors, maps, destructor/scratch
records and reserved future work before allocation/constructor. At exhaustion,
return CapacityExceeded without partial publication or damage to survivors.

## Exact layout proof gates

1. Measure actual sizeof/alignof and exact aligned metadata requests on MSVC and
   Android clang. Report source/toolchain/profile hashes, not a manually summed
   estimate as a native measurement.
2. Leave ComponentRecord slot arrays out. Put copied keys/bases/overrides in the
   charged fixed native mesh payload; no untracked nested allocation. A large
   mesh population may exhaust 8 MiB before8192 components without lowering the
   advertised component ceiling.
3. Include provider store metadata, per-Level masks/generations, pending admission
   leases and every preparation block in the existing pool/metadata accounting.
   Long-lived config competes with transient preparation; no fifth context allowance.
4. Store shared mesh table once (32*80+32*16=3072 encoded bytes maximum);
   64 such tables are192 KiB before native overhead. These are only arithmetic
   estimates. Keep the existing RenderCore <1 MiB metadata guard.
5. Recompute World record, extracted RenderItem and every frame packet/slot/native
   scratch allocation for the appended16-byte value. At8192 values the raw field
   delta is128 KiB per array before alignment; do not assume old sizeof bounds
   still hold or silently expand a capture/packet budget.
6. Test exact-limit success where other budgets fit, one-over rejection and each
   independent byte/count cap. Counts/reservations remain charged through
   Ending/Retiring or unsafe rollback; generation counters never wrap.
7. If a fit/ABI gate fails, stop for a documented correction of representation
   under the same ceilings. Do not solve it by lowering8192/64, raising a pool,
   bypassing native charges or labeling the gate Passed from compilation alone.

## Lifetime obligations

Prepared definitions persist only under Level claims or internal pending-compose/
callback obligations. Component state copies settings; closing a Level invalidates
public model refs immediately and waits for pending users before releasing storage.
No additional Asset scope, validation arena or pool is opened per model/component.

GF logical reservations and L3 resident entries are distinct bounded domains.
Hidden/Ending members retain desired choices but do not automatically pin GPU entries.
Render entries and underlying shared resources retain independent user counts.
Logical component removal/World close releases only its obligations.
Old packet pins keep exact selection generations and all their resources alive.
Native GPU memory retirement additionally follows actual submission/fence completion.

A resident entry with no claims/pins may remain reusable cache. Explicit trim can
retire it after all remaining obligations; it cannot free live/pinned work.
CPU Level/preload demands may remain after zero owners. Hiding retains logical
choices; it does not imply all GPU claims must remain live or that eviction is unsafe.
After eviction/reset, later use legitimately reloads/reuploads the same AssetId.

Before the first cycle, close the workload's model population, drain/trim and
record/freeze the remaining survivor identities, resource categories,
intentional holds and exact baseline counts/bytes. Do not add exclusions or relabel
a growing hold after observing results. At every settled comparison restore that
same state: close the test population and cancel work; release held packets; wait for a
fixed captured last relevant submission; drain actual native obligations; trim
unused cache and pump retirement to acknowledgement; compare only workload-owned
categories against the original same-scoped baseline. Never exclude an unexplained
hold simply to make the comparison pass. Require certified final shutdown.

## Verification map

Existing suites are extended under their current owners; new fixture/probe names
are design targets until registered. Headless tests precede production/device work. Classify failure-stage oracles:
known configuration/graph/mesh-layout failures must precede the corresponding
constructor; material/texture payload faults requested later must precede
payload delivery/upload and produce Failed, even if an owner already exists.
Preparing is not a waiver to publish unvalidated required layout metadata.

| Requirements / SC | Owning coverage and decisive oracle |
| --- | --- |
| FR-001..005 / SC-001,006 | AssetFormatTests, cooker corrupt vectors, RenderSceneBuilder/Renderer tests; exact triangle partition, shared/unused slot, 32/33, correct index offsets/material assignment |
| FR-006..011 / SC-002,006,009 | GameFramework tests/public compile contracts; precedence/reset/origin, stable key reordering, atomic capacity rejection, no fallback, stale/thread/issuer checks |
| FR-012..017 / SC-005,006,009 | SceneFramework/WorldLevelTool/GameFramework; pure combined graph and zero-constructor failure, finite batch credits, exact owner/factory check, pending cancellation and normal lifecycle |
| FR-018..024 / SC-003,004,009 | Asset/RenderCore pin and LevelResidency tests, World/Runtime tests; geometry count stable, shared cross-Level survivor, old packet/new override, GPU lag/trim/reload, fixed-watermark drain |
| FR-025..032 / SC-006,007 | ProjectContent/DocumentCodec/cooker/identity fixtures and both real project checkers; exact source/cooked DEPS, package vs resident sets, old vectors unchanged, failure preserves package |
| FR-033..034 / SC-004,006 | Native layout census and independent tiny-limit controls; exact-limit admission, unbuilt reservations, maps/native/metadata/plan/claim caps, no silent clipping |
| FR-035..038 / SC-007,008,009 | Both real project workflows, architecture/public-header/module checks, clean-cache quickstart and new production evidence; no new edge/native type leakage |

### New source of production evidence

Plan separate mesh-model-production-windows and mesh-model-production-android
runners/protocols, not modifications that relabel Feature 014 ComponentEvidence.
Register new MeshModelCooker, MeshModelCookerAndroid, MeshModelWindowsEvidence
and MeshModelAndroidEvidence fixtures when implemented. Keep old protocols/logs.

Each project supplies a distinct real model/content set. In a production case,
use12 instances of that project's model, six in main and six in a stream; each
model has at least4 authored nodes including pivot+child and a multi-section mesh.
Test per-slot defaults/precedence/reset, transform/visibility isolation, create/
destroy, stream unload/survivors, exact shared geometry and complete readiness.
One project may use a house and the other a different assembly.

Run100 ordered settled cycles. At each recorded baseline include remaining main,
camera and intentional assets; final close drain must observe the fixed submission
watermark, all actual packet/resource/fence retirement and certified shutdown.
No whole-process-zero GPU allocation claim follows while survivors are open.

Require section/material visual observations on Windows and selected MuMu in
addition to machine-recorded mapping/submission witnesses. Include a view with
distinct material colors/textures and record which triangles/section are expected.
Neither descriptor validation nor "Ready" alone proves the pixels are correct.

Negative assessor controls must fail for omitted/duplicated/wrong-material sections,
cross-instance leaks, increasing shared geometry copies, stale refs, unaccounted
holders, GPU lag, lost/conflicting logs, mismatched source/profile/artifact hashes
and unproved shutdown. Synthetic controls certify assessor behavior only.

## Matrix, provenance and acceptance scope

Re-enumerate the applicable inventory for both projects and Legacy/PlayObjects/
LevelStreaming. Current base is18 Windows native cells (Debug/Release/Automation),
12 Android native cells (Debug/Release), plus one complete fixture selection per
platform. New sources/cookers/public headers must compile on both native graphs.
Android execution requires an explicitly selected serial/ADB port/DeviceKind;
build/package success is separate from native/device observation.

New Debug-only production probes do not establish Release callback observation;
Release native execution remains separate. Four production cases cover two
projects x Windows/selected MuMu. The spec's Session 2026-11-12 confirms this
Feature 015 acceptance scope; physical ARM64 is separate and does not block closure.
Record exact device/configuration/workload selections before execution. Neither
old feature evidence nor this product clarification grants ADR acceptance.

Reports bind source revision/dirty input fingerprints, toolchain, platform/project/
profile/configuration, catalog/resource profile, artifacts, device identity and
raw output hashes. Use fresh ignored directories; resume only identical frozen
inputs. Preserve failed/inconclusive attempts, no overwriting or relabeling.

Documentation authoring during planning needs the documentation/link audit only.
Runtime changes require the affected suites, boundary/public compile controls and
eventually full agreed matrix/production scope. The plan itself records no Passed
runtime gate. Physical ARM64, OS-native TERM/INIT, performance/thermal/battery,
TSan/race-free and whole-process peaks retain their separate unobserved meanings.
