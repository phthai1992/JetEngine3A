# Build metadata migration inventory

Status: ADR0017 catalog/resolver and all listed direct consumers are migrated. Legacy raw inputs are restricted to explicitly versioned historical fixtures. Baseline normalized target/source/include/reference inventories matched before adding the missing Android native suites. Compiler dependency evidence and negative fixtures run through the shared validation entry point.

## Resolver contract

The future `Scripts/Build/ResolveJetEngineBuildGraph.ps1` is the single common-metadata loader. It returns the resolved project list, source/public/private/dependency graph, finite capabilities, native executable inventory, platform settings and provenance/catalog hash. The Windows route never loads Android tools/settings or probes its environment. Host fixture checking may resolve Android metadata without probing/installing its toolchain.

The resolved schema retains explicit Projects/Target/Outputs views while callers migrate. Raw overlays are not executable/dynamic PSD1 and cannot silently stand in for resolved Projects. A temporary legacy-input adapter is version-tagged and tested; all consumers still call the one resolver. It is removed only after the full inventory below is migrated.

Empty Projects, a missing required module, duplicate/unknown targets, zero expected native suites or missing capability provenance are errors. A scanner visiting zero expected targets cannot report Passed.

## Consumers and tasks

| Current consumer | Fields or behavior | Atomic migration |
|---|---|---|
| Scripts/Build/Windows/GenerateJetEngineSolution.ps1 | Common Projects/sources/includes plus Windows foundation/toolchain | T010 resolver; T011 consumer |
| Scripts/Build/Android/GenerateJetEngineAndroidProject.ps1 | Projects, references, AllowedReferences/native targets, platform fields | T010 resolver; T012 consumer |
| Scripts/Build/Android/BuildJetEngineAndroid.ps1 | Target/Outputs/configuration and Projects NativeExecutable enumeration | T012 with generator; otherwise test targets disappear |
| Scripts/Build/Android/VerifyAndroidPrerequisites.ps1 | Target/toolchain/shader inputs | T012; fixture-based metadata resolution before probing tools |
| Scripts/Build/Android/CompileAndroidShaders.ps1 | Shader inputs and platform outputs | T012; no duplicated common source list |
| Tests/Architecture/verify-foundation-boundary.ps1 | Both Projects lists, math capability, render/project edges, shipping/test isolation | T010 compatibility resolver first; T011/T012 normalized inventories; T013 fail-closed fixtures |
| Tests/Integration/android-core-math.ps1 | Android native target/artifact metadata | T012; no guessed output names |
| Tests/Integration/android-world-tests.ps1 | Android native target/artifact metadata | T012; same native-silicon rules |
| Tests/Integration/android-prerequisite-validation.ps1 | Copies/mutates raw manifest fixtures | T010 fixture schema; T012 resolve fixture composition/provenance |

Indirect consumers also need regression coverage: Windows VerifyFoundationPrerequisites/StageFoundationRuntime, Android StageAndroidRuntime, generated-output checks, package inspection and Windows-without-Android-prerequisites wrappers. They may retain platform-only fields, but must not independently reconstruct the common graph. Each indirect contract is exercised in T011/T012/T018.

## Cutover and verification

T010 adds a resolver capable of reading legacy and catalog inputs and immediately routes graph-consuming checkers through it. T011 migrates the Windows generator and associated checks; T012 migrates Android generation, builder, prerequisite/shader tools, native runners and fixtures together. Keep Windows buildable and compare normalized source/edge/test inventories before deleting duplicate lists. T013 extends full include checking, not a repair of a silently vacuous earlier checker.

Required negative controls remove ObjectRuntime, Renderer, the shipping target, one Android NativeExecutable, or all Projects, and then run the actual consumer. Each fails for missing coverage. A positive fixture has a complete expected inventory. New modules are default-denied until declared; compiler dependency extraction being unavailable is non-passing for a required extraction gate.
