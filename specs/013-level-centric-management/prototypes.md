# Feature013 independent Level-entry proofs - T013-T016

## Observed proof gate (2026-11-05)

Both independent project-owned v1 providers were built and executed before shared
semantic extraction. They use the existing public GameFramework Host factory/lease
and T010's generic native callback driver, with each project's real game factory
and production codec/ClassInfo/configuration registrations. They do not instantiate
the shared SceneFramework production provider, decode a World, include Framework
Private headers or construct/apply a native World themselves.

| Observation | Sandbox | ContentValidation |
|---|---|---|
| Prepared catalog | 31 records, four v1 Levels, zero kind-4 World records | Independent 31-record/four-Level/zero-World catalog |
| Actual codec/configuration | SavedMover, speed 0.75 / -0.5 | SavedMarker, code 17 / 29 |
| Host-only validation | 4/4 checks, no gameplay construction | 4/4, no gameplay construction |
| Native behavior case | 1/1 passed | 1/1 passed |
| Initial/replacement/restarted World IDs | 1 -> 2 -> 3 in its own process | 1 -> 2 -> 3 in a separate process |
| Surviving main object during streaming | 1:0:1 remains alive in World 1 | 1:0:1 remains alive in World 1 |
| Selectively removed noninitial object | 1:2:1 expires; main survives | 1:2:1 expires; primary survives |
| Session configuration / authored constructions | One / four | One / four |
| CPU prepared bytes at completion | Zero | Zero |

IDs are process-local observations, not identities shared by the two projects.
Tests also assert the actual constructed private type name, old view/object expiry,
session object-domain preservation and no root preparation bytes after commit.
Sandbox observes the real mover's changed placement; ContentValidation observes
stationary surviving placement and actual configured marker construction. Each
loads RoomB as a noninitial fixed proof entry, selectively removes it, opens it as
main and reopens it, with fresh Worlds. No v2 source/default migration is performed.

The existing project-owned RegisterSandboxContentTypes / RegisterContentValidationContentTypes
functions already reside beside their actual LevelStreaming application codecs;
the non-shipping tools/providers consume those registrations and actual game factories
without changing production application selection. No needless shipping helper or
dependency was added solely for the proofs.

## Separate immutable receipts and failure dispositions

Gate-time proof source BuildFingerprint (before later history/registration work):
`88CD8732A83FB79C423C4DC9A1277988E55105BB14BE5F84710E0E0AE3354B3F`.
Catalog SHA-256: `B67B3020315840B8BF1F0267C53604D90CEA6E15145BED381E276FF539C963AD`.

- [Host preparation receipt](../../Saved/V013/p015b/receipts/host-receipt.json),
  SHA-256 `2E4927D692B5823372199F03496D156CB0A126AEAC101A4C4B3D5206CA69A702`.
- [Native proof receipt](../../Saved/V013/p015b/receipts/native-receipt.json),
  SHA-256 `A1BFD8803713CE60368EF61D8F7BED52FD1667D22DE56CA82AEFF8A0D43CE3E8`.
- [Sandbox host](../../Saved/V013/p015b/receipts/Sandbox-host.log) /
  [native identities/behavior](../../Saved/V013/p015b/receipts/Sandbox-native.log).
- [ContentValidation host](../../Saved/V013/p015b/receipts/ContentValidation-host.log) /
  [native identities/behavior](../../Saved/V013/p015b/receipts/ContentValidation-native.log).
- Factory-through-lease/provider regression passed 100/100 before native proofs;
  its exact artifact/log is bound in the native receipt, not a direct-provider double.
- Android arm64 native compilation of both independent providers/tests passed:
  `Saved/V013/t015-android-compile/build.log`. Actual Android execution is T020.

The first Sandbox native compile rejected an implicit empty-brace use of the
explicit RuntimeFailureInjection constructor. The non-shipping call now names the
type explicitly in each project; failed logs remain under
`Saved/V013/t013-t014-build/`, successful retry under `t013-t014-build-retry1/`.
No compile failure was counted as runtime correctness. Initial successful
`Saved/V013/p015/` receipts predate added identity logging; both proofs were rebuilt
and rerun into fresh p015b receipts above. Raw receipts were not overwritten.

## T016 demonstrated common needs and fixed extraction boundary

| Demonstrated need | Finalized owner / compatibility boundary |
|---|---|
| Select a v1 Level directly, without a World wrapper | L6 semantic provider creates a bounded descriptor; L4 creates/closes the sole native World. Preserve explicit legacy World-root defaults. |
| Preserve main/survivor identity while preparing/removing another population | Reuse L5 native groups and L6 managed dispatch; no World storage/extraction/backend rewrite. |
| Replace/reopen as a fresh World while session registrations survive | One qualified native opening path, not an in-place population promotion or fake World asset. |
| Decode actual project configuration before constructing | Public registered codecs and source-charged plan/config/scratch ownership; production extraction remains SceneFramework, not Core/Asset/Runtime schema parsing. |
| Distinct streamed/root attempts, exact finish/cancel and resident demand lifetime | Existing public Host provider seam through ContentSessionLease; <=4 owners / one 4 MiB pool. Copied history is not plan ownership. |
| Observe intent/results without reaching native integration from gameplay | Planned one checked L6 manager and copied values, not a global resolver or new queue; ordinary-authoring/candidate/epoch acceptance remains later tasks. |
| Prepare/package selected Level/technical closure with no required kind 4 | Existing host tool ownership; schema-v2/root/manifest/migration changes remain US1/US6, not hidden in these proof tools. |

Both providers intentionally use a finite in-memory list of the four included
Level assets. This demonstrates the new direct-entry/stream/selective-close need,
not unrestricted AssetId admission, >16 historical assets, all six manager
activities, full candidate/failure policy or production resource acceptance.
No new ownership boundary was needed, so no further ADR review is triggered.
T016 is complete: shared history/value work may proceed; production shared
provider/facade/tool/schema extraction remains governed by the later task graph.

## Later registration reconciliation

T019's boundary check rejected test-support imports from the initial colocated
Private proof/test files. Providers remain project-owned in Private; test drivers
now live under owning Tests roots with project-private witness headers. A generic
TestSupport counted-catalog loader was extracted only after the two-consumer gate.
No checker or shipping dependency was widened. Both proof cases, now also checking
old request history after travel, passed through the integrated 708-case Windows
selection and compile on Android. Final source-bound proof reruns belong to T020;
the earlier gate receipts above remain immutable historical observations.
