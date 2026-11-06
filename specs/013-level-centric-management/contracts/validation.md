# Contract: Feature 013 verification and traceability

- Status: All required whole-feature observations reconciled on 2026-11-06. See [final traceability](../evidence/traceability.md), [named executed cases](../evidence/native-cases.md) and [closure](../closure.md) for acceptance evidence; this contract defines the obligations.
- Scope: Windows and explicitly selected Android/MuMu; physical hardware is not required.
- Related: [spec](../spec.md), [manager](level-manager.md),
  [authoring](authoring-and-migration.md), [runtime](runtime-lifecycle.md).

## Required oracles

Oracle identifiers are local to Feature 013, not replacements for Feature 012 receipts.

| Oracle | Required observation / lowest effective verification | Scenarios |
|---|---|---|
| V01 | Real project startup from one Level, zero required WorldDocument assets, valid empty root, no camera fabrication | US1-S1, US1-S2 |
| V02 | Startup-only edit selects another Level; strict old/new INI/schema conflicts, bad/excluded default, path/meta/identity validation; no fallback | US1-S3, US1-S4 |
| V03 | One ordinary public header/type/getter and all six management activities from both PlayGame and PlayObject, consistent results; no native integration includes | US2-S1, US2-S2 |
| V04 | Exact epoch, explicit outer issuer, game-getter after object self-removal, stale session/World/Level/object, inherited visitor/candidate ceilings, own-only candidate visibility/lookup, candidate trim/Configure/cleanup denial | US2-S3 |
| V05 | Open A+B+C -> D; all old populations end, fresh World/Level/Object identities, session game survives; same-main reopen and opening an additive asset both restart | US3-S1, US3-S2 |
| V06 | Safe preflight failure preserves old World; post-close required activation faults expose no partial World; safe worldless manager recovery versus retained unsafe cleanup | US1-S3, US2-S4, US3-S3, US3-S4 |
| V07 | Included undeclared AssetId stream, one instance/asset, persistent-load no duplicate, 16 admitted slots/rejected 17th; >16 historical successful/failed/cancelled assets reclaim only after acknowledgement, preserve terminal tokens and never auto-retry/rebind | US4-S1, US4-S3 |
| V08 | Selective authored/dynamic/Pending member cleanup exactly once, survivor identity/time/viewpoint preservation, generation retirement; persistent unload rejects | US4-S2, US4-S3 |
| V09 | Main-only viewpoint/initial set, <=4 required populations and no partial publication; no recursive initial activation or viewpoint takeover when the same asset streams | US4-S4 |
| V10 | Preload zero constructors/hooks/native population/draws, retained configuration activation, minimum Loaded/coalesced Active semantics, unload/cancel acknowledgement | US5-S1, US5-S2 |
| V11 | Hidden but updating Level, member flag preservation, no extra hooks, explicit viewpoint policy and generation-qualified render observations | US5-S3 |
| V12 | Shared 64-record saturation/eviction across open/stream/preload/unload, explicit kind/asset metadata, terminal stream history after travel, candidate commit/cancel, fairness, failure latch | US2-S2, US3-S3, US5-S2 |
| V13 | Exact v1/v2 source/cooked schema and DEPS/golden vectors, wrong version/type/codec, local-only viewpoint, cycles/duplicates and charged scratch/destructors fail before constructors | US1-S2, US1-S3, US4-S4 |
| V14 | Structural dry-run changes no authored source; staged real-codec/plan receipts precede apply; missing/stale receipt or input/preimage rejects; interrupted resume/rollback stops on user edits; shared Common yields distinct entries and leaf/source identities survive | US6-S1 |
| V15 | Exact Level-root package membership including never-loaded manual targets, kind5->5 validation, closure versus residency separation, manifest dispatch, two equal cooks/atomic failed cook and both project codec checkers/APKs | US6-S2 |
| V16 | >=100 mixed cycles per project with >=2 main/2 additive assets, >64 historical visual tuples, unchanged profiles/caps, shared held packet/real incomplete fence safety and exact final retained set | US6-S3 |
| V17 | Real surface reload during preparation/play preserves identity; actual session reset expires managers/tokens and drains old work; graceful final shutdown on both projects/platforms | US6-S3 |
| V18 | Legacy/PlayObjects regressions, old World-root compatibility and explicit recook behavior, factory-through-ContentSessionLease provider forwarding/unwind, ownership/ordinary-header/parser/native/Private/singleton negative fixtures on both native graphs | US6-S4 |

These recipes include the spec's edge cases, not just happy-path acceptance.
Old resource tests remain regression tests; new roots/manager/history/mapping cases
must be added at the owning module, with production evidence where a double is insufficient.

## All functional requirements

| Requirement | Oracles |
|---|---|
| FR-001 | V01, V14 |
| FR-002 | V01, V05 |
| FR-003 | V02, V06 |
| FR-004 | V03, V04 |
| FR-005 | V03, V07, V10, V12 |
| FR-006 | V05, V08, V16 |
| FR-007 | V05 |
| FR-008 | V06 |
| FR-009 | V03, V12 |
| FR-010 | V07, V15 |
| FR-011 | V07, V12 |
| FR-012 | V08 |
| FR-013 | V09, V13 |
| FR-014 | V10, V16 |
| FR-015 | V11 |
| FR-016 | V04, V18 |
| FR-017 | V06 |
| FR-018 | V06, V08, V12 |
| FR-019 | V08, V16, V17 |
| FR-020 | V13, V15 |
| FR-021 | V14, V18 |
| FR-022 | V07, V10, V12, V13, V16 |
| FR-023 | V01, V05, V07, V14, V16 |
| FR-024 | V12, V17 |

## All measurable outcomes

| Outcome | Required acceptance |
|---|---|
| SC-001 | V01/V02 in both independently authored projects; no hidden cooked World wrapper counted as Level-only completion |
| SC-002 | V03/V04/V06/V12 cover all six activities and both issuer contexts, including rejected permissions |
| SC-003 | V05/V07/V08/V16 census across >=100 cycles, fresh versus surviving identities, unchanged caps |
| SC-004 | All V01-V18 and all 23 scenarios, with actual platform-appropriate observations and explicit limits |
| SC-005 | V15 independent wire/closure oracle, two deterministic packages and failed publication preservation |
| SC-006 | V14 two actual project migrations and V18 full old-profile matrix |

## Native/compiler/package matrix

- Both projects: Sandbox and ContentValidation, with independent actual codecs/content.
- Windows: Debug/Release/Automation, Legacy/PlayObjects/LevelStreaming.
- Android arm64: Debug/Release, same profiles/projects, execute on the explicitly
  selected MuMu. Preserve native-bridge/device/API/serial/ADB-port provenance.
- Public-header compile and actual compiler include evidence on both graphs; no
  Android prerequisite probing by Windows-only generation/build.
- Platform fixtures cover new schemas and old compatibility, actual production
  content checkers, source operations, byte/key golden vectors and PC/APK closure.
- Serialize project/profile matrices when host tools or staging outputs are shared.
  Register sources only after files exist and only in authored module/validation catalogs.

The 30 primary native selections (18 Windows + 12 Android) are a required matrix,
not a promised case count. Add focused schema-2 legacy-mode fixtures and final
Level-root production cases; never reinterpret old receipts as those observations.

## Production and evidence rules

Run the mixed main-open/stream workloads in both real applications on Windows and
MuMu, not only headless providers. Preserve shared mesh/texture/tuple tests, at least
two held packet leases and real incomplete-fence/multi-frame upload observations.
Drain/trim and verify the exact final main-Level retained resource set, not an
obsolete assumption that the fixture is named Common.

Capture request/prepared/close/activation/outcome timings and actual requested/
reserved/current/high-water bytes for plan/native/metadata/CPU/GPU/retiring/IO/
packet categories. Identify sampled maxima as sampled; no total-process-heap,
hitch/FPS/thermal or zero-blocking activation guarantee is inferred.

Each receipt binds source revision/dirty BuildFingerprint, resource-profile hash,
catalog/schema hashes, project/profile/configuration and selected host/device.
Revalidate receipts after build-affecting source changes. Store raw generated
evidence under Saved/Intermediate/DerivedData, authored summaries under the feature.

Actual MuMu Foundation surface recreation is acceptable in the requested scope;
do not claim an unobserved physical device or OS TERM/INIT mechanism passed.
Compilation/installation/headless ordering cannot replace required real GPU or
surface observations. Preserve failed/inconclusive attempts and dispositions.

## Final reconciliation (T109)

All 18 oracles, 24 FRs, six SCs and 23 scenarios map to current executed evidence
in [traceability](../evidence/traceability.md). The six manager activities execute
from both issuers, including terminal stream history after travel. The ordinary
public example also compiles the entire surface for both bases; compilation alone
is not used as runtime acceptance.

The final `Saved/V013/p9/final-index.json` binds 30 selected native receipts, two
fixture inventories, four real production applications, four real lifecycle
applications, measurements and the executed quickstart. Original live or archived
binary hashes, report hashes, includes, cooked inputs, build/toolchain receipts,
APK/checker/codec artifacts, logs, guide and selection inventories are reconciled.
BuildFingerprint is `CFCE4E96AEF5D407FB71E1AE7F92862336D4FE35AD66440D447D7EC435C85146`;
resource caps/profile are unchanged. Host-only authoring observations and actual
Windows/MuMu runtime/GPU/lifecycle observations remain separately identified.
No mandatory observation in the agreed target scope remains open.

## Historical planning-time checks

During this specification/plan workflow, validate document links/fences, all 24
FRs/six SCs/23 scenarios/18 oracles and the read-only implementation gate. No native,
package or production scenario is Passed merely because this contract exists.
