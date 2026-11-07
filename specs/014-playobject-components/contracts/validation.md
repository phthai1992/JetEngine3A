# Validation and Delivery Contract

Status: required future evidence; no listed case has been run for a component
implementation merely because planning artifacts exist.

## 1. Catalog integration

Scripts/Build/JetEngineModules.psd1 explicitly owns production/test source lists.
Add new cpp files to their existing module/test targets before they are expected
to compile. Both platform graphs consume that catalog; no extra runtime module.

Extend Tests/Validation/JetEngineValidation.psd1 with ordinary-header fixtures and
component fixture checks. Preserve all current suites and negative controls.
Use Tests/Architecture/verify-object-access-contracts.ps1 for positive/expected-
failure component authoring probes, not an invented parallel checker.

## 2. Independent story oracles

| Story | Focused cases / proposed files |
| --- | --- |
| US1 | PlayComponentAdmissionTests.cpp, PlayComponentLookupTests.cpp; type/key/multiple-instance/ref state, root second-admission failure and exact-size preconstructor rejection |
| US2 | PlayComponentMutationTests.cpp; fixed cohorts, self/peer removal, 100 cycles, key reuse, issuer invalidation, no owner restart |
| US3 | PlayComponentLifecycleTests.cpp, PlayComponentCloseFailureTests.cpp; once-only hooks, all Stops before Releases, candidate rollback, safe/unsafe cleanup and epoch exhaustion |
| US4 | SceneComponentTests.cpp, World/Tests/EntityReparentTests.cpp; cycles, foreign/root rejection, apply-time poses, shear/conditioning, tokens and cascade |
| US5 | MeshComponentTests.cpp, CameraComponentTests.cpp; four mesh parts, explicit camera selection, tuple/visibility/resource sharing, old visual compatibility and surface survival |
| US6 | SceneFramework/Tests/ComponentCompositionTests.cpp; host parser/cooker/wire/migration fixtures, real codec checker and zero constructors for malformed data |
| US7 | SandboxComponentTests.cpp, ContentValidationComponentTests.cpp; independent custom types, platform/config/profile coverage and production observations |

GameFramework test filenames above belong under Framework/Source/GameFramework/Tests
unless qualified otherwise. Register each in the authored catalog.

## 3. Consumers

Sandbox owns SandboxHealthComponent and two distinct owner classes using it.
ContentValidation owns ValidationLifetimeComponent and two distinct owner
classes using it. Config/event-driven health and time/lifetime behavior provide
different capabilities; do not move them into Engine or duplicate the dispatcher.

Register their real component codecs in each existing LevelStreamingApplication
and content checker. Add project-owned v3 fixture Levels without rewriting
original migration inputs or old compatibility roots.

## 4. Resource and authority gates

Before adoption, report aligned sizeof/RequestedBytes on Windows and Android for
owners, root wrappers, component records/indices/keys, scene operations, commands,
provider/source metadata and configuration. Account all allocations and apply
the exact 4-MiB/8-MiB caps; test each count/byte limit independently with tiny limits.

Enforce ComponentRecord <=160 B and SceneMutationRecord <=64 B on each graph.
Measure aggregate fit; do not infer it from these individual bounds alone.
No claim that all maxima can be reached simultaneously with arbitrary settings.

Required permission controls include component issuer plus owner, nested visitors,
saved views/game getters after self-removal, candidate own-only limits, Stop/
Release ceilings and wrong-thread rejection before provider reads.

## 5. Production evidence is separate

Add planned Tests/Integration/ComponentEvidence.ps1 and
component-production-windows.ps1 / component-production-android.ps1. They must
bind selected source/profile/build artifacts and original raw logs as current
evidence runners do. Use explicit component diagnostic stage/witnesses, bounded
retention and positive/negative assessor controls.

Append componentProbe=false to EngineRuntime SourceBootOptions in
Engine/Source/Runtime/EngineRuntime/Public/LevelTransitionTypes.h. Propagate it
through LauncherProjectBootstrap and existing FoundationHost flag adaptation;
Windows uses JETENGINE_COMPONENT_PROBE and Android uses
debug.jetengine.component_probe. Reject simultaneous legacy resource/component
probe selection. Both project factories select their component probe games only
under this opt-in flag; normal factories/default Level content stay unchanged.

Expose actual component census through copied ContentStatistics, not counters
invented by the probe. Restore environment/device properties after runs, retain
failed reports and invalidate intervals with diagnostic/export loss.
Validate the full (registry domain, session failure serial) diagnostic group key,
index/count and byte caps; reject mixed or conflicting parts. World travel must
not reuse serials. Test counter exhaustion and incomplete groups as negative
assessor controls, not only duplicate hook counts.

Observe for both projects: Pending→Ready→Ending/Expired, at least 100 successful
mutation cycles, no hook replay, four meshes + camera, no implicit camera takeover,
selected camera removal, surface survival, target-Level cleanup, real frame/GPU
resource readiness and final component/resource census. Held packets and native
fences must drain under existing ownership; final logical removal is not proof
of GPU completion.

Synthetic assessor tests are fixture evidence only. Preserve previous
PlayObjectEvidence/LevelStreamingEvidence meanings and old failed/deferred reports.

## 6. Coverage and completion

Windows Debug/Release/Automation and Android Debug/Release retain their declared
Legacy/PlayObjects/LevelStreaming applicability. Full native/fixture selections
cannot be replaced by focused runs. Android runtime execution requires explicit
device serial/kind/server port; compilation is reported separately.

No physical ARM64/FPS/thermal/TSan claim follows from Windows/MuMu or these tasks.
Every result remains Passed/Failed/Deferred/Inconclusive as observed.
Trace all FR-001–FR-044, SC-001–SC-010 and 42 acceptance scenarios to actual
tests/receipts in the feature's future evidence directory before closure.

Use [quickstart](../quickstart.md) for commands and expected observations.
