# Quickstart: validating Feature 015

Status: accepted-target run guide, 2026-11-12; implementation is pending. No feature implementation/native/device
result is claimed. Read [plan](plan.md), [contracts](contracts/README.md) and
[ADR-0028](../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md)
first. Commands below are split between current inspection/regression and planned
feature entry points; future commands become runnable only after implementation.

## Prerequisites and scope

- Run from a Windows PowerShell5.1 session; scripts below use process-local
  ExecutionPolicy Bypass. Use the repository's configured MSVC/Windows SDK,
  pinned foundation and Android toolchain when selecting Android.
- Record actual Git revision/dirty fingerprint, compiler, project/configuration/
  composition, catalog/resource-profile hashes and selected device identity.
- Before dependent implementation, verify the recorded ADR-0028 acceptance and
  target synchronization through T003/T004 after their prerequisites; do not
  request approval again for unchanged scope. Feature015 Windows/MuMu acceptance
  scope is confirmed in the spec's Session 2026-11-12; physical ARM64 is separate
  later work. This clarification is not ADR approval or inherited Feature014 evidence.
- Use a fresh ignored output directory for each attempt. Keep failed artifacts;
  use a new suffix rather than overwriting. Never clean authored content to reset
  the test; use isolated fixtures or separate generated roots.
- Native build/validation processes sharing generated roots must run sequentially.
  Android execution always names an authorized current serial/port/DeviceKind;
  do not silently reuse an old feature's emulator address.

All path examples use the current workspace; change repo if checked out elsewhere.

## Current commands: inspect the selection and baseline

These are supported today. Listing does not build or execute workloads. A baseline
pass says nothing about unimplemented sections/model functionality.

```powershell
$repo = 'D:/working/prj/GameEngineNative/JetEngine'
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo/.specify/scripts/powershell/check-prerequisites.ps1" -Json -PathsOnly

powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo/Tests/Validation/run-validation.ps1" -Platform Windows -Configuration Debug -Scope Native -Project Sandbox -CompositionProfile LevelStreaming -Module GameFramework -List

powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo/Tests/Validation/run-validation-matrix.ps1" -Platform All -List

python "$repo/Tests/Documentation/verify-documentation.py"
```

Expected: selected directory is Feature015 independent of actual Git branch;
known suite IDs enumerate successfully; current complete base plan contains18
Windows native selections,12 Android native selections and two platform fixture
selections. Re-enumerate after feature fixtures are registered.

Focused regression command after code changes (current runner/selector, not a
new Feature015 production protocol):

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo/Tests/Validation/run-validation.ps1" -Platform Windows -Configuration Debug -Scope Native -Project Sandbox -CompositionProfile LevelStreaming -Module GameFramework -OutputDirectory "$repo/Saved/Validation/015/framework-debug-a1"
```

Repeat affected Asset/RenderCore/World/Renderer/SceneFramework owners as appropriate,
then full agreed matrix. The runner compiles selected production/contract graphs;
do not pass old build receipts after changing native inputs.

## Planned preparation: author, cook and check

The source forms and new CLI behavior in this section are NOT implemented yet.
See [mesh grammar](contracts/mesh-content.md) and
[model grammar](contracts/model-authoring.md); do not infer that existing tools
already accept JETMESH2, kind6 or --schema4.

1. In each project, author distinct content. Keep existing JETSCENE1 material/
   texture sets; add a JETMESH2 mesh with wall/roof/glass-like distinguishable
   regions, three slots and at least three sections. Include fixtures with two
   sections sharing a slot, disconnected triangles, unused defaults,32 vs33 bounds.
2. Add a .jetmodel with shell, door_pivot, door and porch. Use the existing owner
   @root; door is parented to door_pivot. Also prove a model using existing legacy
   geometry plus explicit material, without recooking that geometry.
3. Create opt-in Level-v4 data using the new schema4 authoring path. Declare six
   instances in main and six in a stream, choose a separately declared camera,
   add preparedModels for runtime-only creation and runtimeMaterials alternatives.
   Keep old entry Levels/default startup unchanged for compatibility coverage.
4. New build integration cooks independent legacy technical sets, then sectioned
   meshes against the validated catalog, then models/Levels. The current rule
   requiring exactly three outputs per technical input must change only for the
   explicitly new input kind. Final closure must fit64 files/two shader recipes.
5. Run both project-linked pure checkers against isolated candidates. A bad
   section/slot/graph/override or insufficient known expansion must fail with
   source context and zero corresponding gameplay constructors.

After the proposed code exists, this existing build wrapper is the supported
end-to-end integration path, extended for the new content (currently it covers
only old formats):

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo/Scripts/Build/CookLevelStreamingContent.ps1" -RepositoryRoot "$repo" -Project Sandbox -Platform Windows -OutputDirectory "$repo/Saved/Validation/015/cooked-sandbox-a1"

powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo/Scripts/Build/CookLevelStreamingContent.ps1" -RepositoryRoot "$repo" -Project ContentValidation -Platform Android -OutputDirectory "$repo/Saved/Validation/015/cooked-validation-android-a1"
```

Expected after implementation: fresh/cold cook succeeds; identical repeat inputs
produce identical bytes/keys/membership; malformed candidates leave the successful
package unchanged. Unused defaults/runtime alternatives are packaged but do not
create resident demands. Legacy source/Level vectors stay identical.

## Planned feature-specific fixture and production entry points

The following scripts/check IDs are design targets, NOT currently available.
Register implementation and negative controls in the current validation catalog
before using these commands. Existing ComponentEvidence remains Feature014-only.

```powershell
# Future protocol/runner: both projects, Debug instrumentation.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo/Tests/Integration/mesh-model-production-windows.ps1" -Project All -Configuration Debug -OutputDirectory "$repo/Saved/Validation/015/production-windows-a1"

# Future self-tests do not launch/install/contact a device.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo/Tests/Integration/mesh-model-production-windows.ps1" -RunSelfTests

# Future Android production: fill these from the explicitly selected current target.
# $serial and $adbPort must be supplied; no default device is chosen.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$repo/Tests/Integration/mesh-model-production-android.ps1" -Project All -Configuration Debug -DeviceKind MuMu -DeviceSerial $serial -AdbServerPort $adbPort -OutputDirectory "$repo/Saved/Validation/015/production-android-a1"
```

Planned fixture IDs (not yet implemented): MeshModelCooker, MeshModelCookerAndroid,
MeshModelWindowsEvidence, MeshModelAndroidEvidence. Future production runners
must document the flags above when implemented, reject unsupported selections and
record Debug-only probe capability. Release native coverage stays separate.

## Workload and expected observations

Freeze the baseline before cycle1 with the workload model population closed and
drained/trimmed, keeping only documented survivors such as the camera/main Level.
If warming the environment, do it before this freeze. Compare each cycle end to
that identical state; never add exclusions after observing growth.

1. With one then12 instances, geometry resource count for unchanged mesh content
   stays constant while owner/component instance counts grow. Count material/
   selection/scope-claim differences separately; they need not stay constant.
2. Set/reset one wall slot on one instance. Verify instance > node > mesh default,
   correct origin, unchanged11 other instances and untouched local slots/branches.
   A rejected slot/catalog/capacity mutation retains the old accepted selection.
3. Move a root; rotate one door pivot; hide/show a mesh and an owner. Verify correct
   transforms/gates and no cross-instance edits. Section changes never create
   additional components/Entities. Compare source-initial behavior with behavior
   added through a Ready runtime-created owner: the latter joins a later normal
   cohort and must not repeat owner Prepare/Start.
4. Force one material pending/failed. The entire affected mesh stays non-Ready/
   absent while independent ready meshes can render. No wrong-material fallback
   or success with only the ready sections.
5. Hold an old packet, change a material, then destroy/unload. Old packet bindings
   remain intact until release/fence completion; six cross-Level survivors remain
   correct. A fixed captured submission watermark must actually complete.
6. With no model objects, observe separate Level/preload, cache, preparation,
   packet and GPU-fence hold reasons. Drain/trim only eligible work; record the
   same baseline with surviving main/camera/intentional resources explained.
7. Repeat100 settled cycles. No unexplained growth in unused workload resources;
   compare after certified drain/trim, not arbitrary sleeps.
8. Reload the host surface and verify stable survivor identities/overrides. Close
   the session with certified preparation/packet/resource/native drain.
9. Independently inspect Windows and selected MuMu pixels for all expected
   material regions/transform effects. Bind captures to correct app/case/artifacts;
   a validated descriptor or "Ready" alone is insufficient.
10. Run negative assessor controls for bad mapping, missing/duplicate sections,
    cross-instance mutation, geometry duplication, stale references, GPU lag,
    unresolved holders, log loss and mismatched provenance.

Use the [verification map](contracts/lifetime-and-validation.md) for FR/SC ownership.
Record raw native output, each platform/configuration selection and four real
project/platform production cases separately. Failed/Deferred/Inconclusive keep
their meaning. A successful emulator run does not establish physical ARM64,
OS TERM/INIT, thermal/battery, race freedom or universal FPS.

## Completion boundary

The feature is ready for closure only after its agreed gates are actually observed.
Design and the105-task backlog now exist; ADR-0028 acceptance is recorded.
Next verify T001–T004 baseline/traceability/authority prerequisites, then execute
the accepted backlog. Reuse the existing approval for unchanged scope; every
compiler/accounting/two-consumer/native/device gate remains mandatory.
