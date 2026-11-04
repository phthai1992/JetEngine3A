# US1 — saved World startup

Final reconciliation: **2026-11-05 (Asia/Bangkok)**. Scope: **Phase 3,
T027–T050 complete**. T051 onward remains separate work.

Both projects start their own saved Default World with persistent Common and
initial RoomA; RoomB remains declared and unloaded. Included Alternate starts
Common + RoomB. INI selection requires no placement/factory edit. Invalid defaults
have no fallback, and invalid actual codec configuration fails before any initial
population. This is the saved-startup MVP, not additive streaming acceptance.

## Delivered behavior and task evidence

| Tasks | Implemented result and observation |
|---|---|
| T027–T030 | Test-first source/INI/sidecar/path/limit/identity checks, real constructor-only codec admission/unwind, deferred startup and source-operation cases. Original deferred probes and self-removal/later-Ready cases have actual red-to-green runs. |
| T031–T035 | Bounded immutable World/Level/value views, private TOML/INI/meta parsing, exact semantic/version/type/depth/size and direct DEPS validation, explicit ClassInfo-backed codecs and charged config/scratch. Registered noexcept destructors run before any block returns. |
| T036–T038 | Canonical DVAL/DEPS/JETCOOK2 and explicit key/digest recipes; atomic host-file save with unchanged timestamps, no overwrite, duplicate/new identities, moves preserving sidecars and repairing World/INI/root referencers; contracted CLI. |
| T039–T043 | Four-plan/source-pool ownership, fresh uniquely owned providers, public host factory and immutable boot/catalog injection. Required plans and all native/managed Level scopes reserve before construction. Persistent/declaration/object cohorts Prepare, BeginPlay once, Start/settle and every Ready before atomic publication. |
| T044–T049 | Schema-2 technical namespaces, merged counted catalog and both shader recipes, isolated LevelStreaming generation/staging and distinct project-owned content/codecs/factories. Existing Legacy/PlayObjects factories remain selected independently. |
| T050 | Current-source native/header/compiler-include/APK matrix below, source/cook/wire oracles, compatibility regressions and explicit failed-attempt disposition. |

Candidate lookups remain Pending without a borrow. Hook-created children remain
in their next cohort. A required Prepare/Start/Ready failure rolls back every
initial population, with all Stops before Releases, including a member that
already requested self-removal. Specific first ending causes remain intact.
Failure latches instead of repeating constructors every frame. Session Initialize
and host startup observation are separate from World Ready.

## Same-source native matrix

Every selected row is Passed, with public compile contracts and actual compiler
include extraction Passed. Every Android row also passed APK inspection and
executed on the selected MuMu. **13 selections; 7,529/7,529 case executions.**

| Platform | Project | Profile | Configuration | Cases | Receipt |
|---|---|---|---|---:|---|
| Android | ContentValidation | LevelStreaming | Debug | 562/562 | [Passed](../../../Saved/Validation/012p3-final/ACL-R5/Android-Debug/report.json) |
| Android | ContentValidation | LevelStreaming | Release | 562/562 | [Passed](../../../Saved/Validation/012p3-final/ACL-R5/Android-Release/report.json) |
| Android | Sandbox | LevelStreaming | Debug | 562/562 | [Passed](../../../Saved/Validation/012p3-final/ASL-R5/Android-Debug/report.json) |
| Android | Sandbox | LevelStreaming | Release | 562/562 | [Passed](../../../Saved/Validation/012p3-final/ASL-R5/Android-Release/report.json) |
| Android | Sandbox | Legacy | Debug | 562/562 | [Passed](../../../Saved/Validation/012p3-final/ASN/Android-Debug/report.json) |
| Android | ContentValidation | Legacy | Debug | 562/562 | [Passed](../../../Saved/Validation/012p3-final/ACN/Android-Debug/report.json) |
| Android | Sandbox | PlayObjects | Debug | 562/562 | [Passed](../../../Saved/Validation/012p3-final/ASP/Android-Debug/report.json) |
| Android | ContentValidation | PlayObjects | Debug | 562/562 | [Passed](../../../Saved/Validation/012p3-final/ACP/Android-Debug/report.json) |
| Windows | Sandbox | LevelStreaming | Debug | 611/611 | [Passed](../../../Saved/Validation/012p3-final/WSL/Windows-Debug/report.json) |
| Windows | Sandbox | LevelStreaming | Release | 589/589 | [Passed](../../../Saved/Validation/012p3-final/WSL/Windows-Release/report.json) |
| Windows | Sandbox | LevelStreaming | Automation | 611/611 | [Passed](../../../Saved/Validation/012p3-final/WSL/Windows-Automation/report.json) |
| Windows | Sandbox | Legacy | Debug | 611/611 | [Passed](../../../Saved/Validation/012p3-final/WSN/Windows-Debug/report.json) |
| Windows | Sandbox | PlayObjects | Debug | 611/611 | [Passed](../../../Saved/Validation/012p3-final/WSP/Windows-Debug/report.json) |

The Windows solution builds both shipping applications. CombinedTests executes
both actual saved-startup application factories against their distinct cooked
catalogs/codecs, including Default, Alternate and bad configuration. The selected
Windows report lists BuiltProjects=ContentValidation/Sandbox; the independent
[ContentValidation Debug build receipt](../../../Saved/Validation/build-receipts/LevelStreaming/ContentValidation/Windows-Debug.json)
binds its own thin factory header, generated composition and production binary.

The [reconciliation audit](../../../Saved/Validation/012p3-final/phase3-reconciled.json)
checks source identity, selected statuses, named case totals and hashes of 1,066
production/input/compiler artifacts plus 202 unique native executables, with zero
mismatches. [Before](../../../Saved/Validation/012p3-final/source-final-before.json)
and [after](../../../Saved/Validation/012p3-final/source-after.json) use the same
build-input fingerprint:

- Revision: `9f446e11f840c2af429110c50aeeb00abe5b646b` with the recorded dirty tree.
- Build inputs: `C003B175A3B7C8FD246017921A871343ED7B412C7B0962AB04A54AD95382085E`.
- Unchanged resource profile: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.

Only execution-status/evidence documentation changed after the native matrix;
those edits do not change native/host build inputs. Receipts retain their original
dirty fingerprints rather than being rewritten to pretend documentation was tested.

## Source, cook and build-script validation

The final [source/cook probe](../../../Saved/Validation/012p3-final/source-cook-final/report.json)
and [log](../../../Saved/Validation/012p3-final/source-cook-final.log) pass both
projects and the multiple-input fixture. An independent Python scalar/header/key/
closure oracle matches seven scalar golden vectors and full definition envelopes.
Repeated identical cooks preserve bytes and timestamps. A bad default or failed
second technical set leaves the prior successful package intact. Supported moves
preserve identity and update referencers/configuration. Two technical namespaces
preserve legacy payload bytes/keys, retain both shader recipes, and include the
initially unloaded Level's material-to-texture closure without flattening DEPS.

[Final generated-output checks](../../../Saved/Validation/012p3-final/generated-output-final.log)
pass deterministic/isolated selection for three profiles on both platforms and
projects. Current Windows/Android ownership scans pass 18 modules, with actual
compiler extraction also supplied by every native row. The earlier complete
[fixture matrix](../../../Saved/Validation/012p3-fixtures/summary.json) passed;
after the Android path/runner fixes, only affected generated-output/ownership
checks and source/cook probes were rerun. Native tests were reused once their
exact current build-input identity and artifact hashes had been established.

The source-owned 4 MiB plan/config/boot reservation remains deducted from the
existing CPU allowance (Asset 156/56 MiB minus metadata); global object/native,
metadata, catalog and shader caps are unchanged. Native expansion, partial/throwing
decode and exact noexcept cleanup are exercised before gameplay construction.

## Device provenance and limits

MuMu instance 12; serial `127.0.0.1:16768`; API35; model ASUS_AI2201_A;
reported ABIs x86_64/arm64-v8a/x86, kernel aarch64, native bridge libnb.so.
Tests are actual compiled arm64 execution through the emulator. Final local ADB
ports and connection logs are retained per report; reconnect is limited to the
explicitly selected local serial immediately before execution.

No physical-device, shared real-GPU-fence, graphical surface-recreation,
100-cycle reclamation or performance acceptance is inferred here. Additive load/
unload, public World recovery, preload, per-Level resources and full production
acceptance remain their later task phases.

## Failure and retry disposition

Failed and superseded receipts remain under Saved; none are promoted into the
matrix above. Integration corrected typed PowerShell variable/path checks, an
MSVC constructor argument, shared FSL writes, old six-file APK assumptions,
shader-array grouping and a negative probe's lingering native exit code.

The [self-removal regression red run](../../../Saved/Validation/us1-ready-removal-red.log)
failed 88/89; [green](../../../Saved/Validation/us1-ready-removal-green.log)
passed 89/89 after initial Ending members were retained through all Ready hooks.
This also removes premature managed Ready census output.

Host temporary-file publication now uses long Windows filesystem paths without
changing portable relative-path limits. Android CMake/Ninja object paths use
short intermediate aliases LS/S and LS/C plus an object-path limit of 250;
binary profile names, APK IDs and resource budgets are unchanged. Superseded
[ContentValidation path failures](../../../Saved/Validation/012p3/ACL-All/summary.json)
are retained separately from the passing matrix.

ADB connection loss/orphaned log pipes and fast-process exit handling initially
prevented device runs. The runner starts its selected local server with redirected
handles, waits only for the starter process, captures its handle and reconnects
immediately before the harness. The [failed pre-fix run](../../../Saved/Validation/012p3-final/ASL/summary.json)
is distinct from the final passing native execution.

## Governance and completion

Accepted ADR-0025 and both concrete project proofs precede shared extraction.
Requirements checklist markers remain read-only (16/16). No extension hook file
or executable pre/post-implement hook is registered. No new Core responsibility,
ClassInfo/ObjectId/EntityId layout, GC/RC/reflection mechanism, Forge exception
or resource-budget increase is introduced. Generated artifacts remain ignored.
Phase 3 is complete; the complete feature remains open at T051–T113.
