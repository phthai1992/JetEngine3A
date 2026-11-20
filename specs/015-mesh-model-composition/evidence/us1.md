# Feature 015 US1 Verification Evidence (`T030`–`T032`)

**Feature**: `015-mesh-model-composition`
**Milestone**: Phase 3 US1 — Render one mesh with multiple material regions (`T013`–`T032`)
**Recorded**: `2026-11-17`
**Source Revision**: `ef77bde646ac2fb4f6c538b5ea741c185c63ac97`
**BuildFingerprint**: `CED7ECECBBEA4530C4F9DF1FE5CF03962587C920F9FFE9F9BC4B99D5A384E00C`

> Scope note: This checkpoint records focused format, residency, extraction, render, direct-codec, public-header, opt-in Windows render/capture, and Android Debug compilation evidence for US1. Full platform validation matrix and MuMu device execution remain open until US6.

## 1. Focused Native & Fixture Verification

| Check | Command / Scope | Platform / Target | Result | Observed Counts / Details |
| --- | --- | --- | --- | --- |
| Focused Windows Debug Suites | `run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -SuiteIds AssetFormatTests,RenderCoreTests,WorldTests,RendererTests,SceneFrameworkTests,GameFrameworkTests,WorldLevelToolTests,RuntimeTests,GameFrameworkPublicContract,PublicContract,SandboxLevelStreamingContentCheck,ContentValidationLevelStreamingContentCheck` | Windows `MSVC 19.29.30159.0` (`t032-focused-win`) | `Passed` (`280501 ms`) | `AssetFormatTests` `32/32`, `RenderCoreTests` `22/22`, `WorldTests` `62/62`, `RendererTests` `16/16`, `SceneFrameworkTests` `27/27`, `GameFrameworkTests` `220/220`, `WorldLevelToolTests` `31/31`, `RuntimeTests` `152/152`, `SandboxLevelStreamingContentCheck` `1/1` (`gameplayConstructors=0`), `ContentValidationLevelStreamingContentCheck` `1/1` (`gameplayConstructors=0`), `GameFrameworkPublicContract` `Passed`, `PublicContract` `Passed` |
| Public Compile Contracts | `Tests/Architecture/verify-object-access-contracts.ps1 -Platform All` | Windows (`MSVC v142`) & Android (`NDK 21.4.7075529 Clang++`) (`t032-public-contracts`) | `Passed` | All discovered public module headers compiled (`exit=0`); positive gameplay authoring contracts passed (`exit=0`); negative probes (`invalid-mesh-model-native.cpp`, `invalid-mesh-model-provider.cpp`) rejected as expected (`exit=2` Win / `exit=1` Android) |
| Cooked Fixtures | `Tests/Content/test-cooked-fixtures.ps1` | Windows host tools | `Passed` | Deterministic legacy vectors + `MeshSections` `JETCOOK3`/`JETMESH2` format, key, and invalidation checks |
| Android Debug Builds | `BuildJetEngineAndroid.ps1 -CompositionProfile LevelStreaming -Configuration Debug` (`android-sandbox-debug.log`, `android-cv-debug.log`) | Android `arm64-v8a` (`Sandbox` & `ContentValidation`) | `Passed` | Both `Sandbox` and `ContentValidation` Debug APKs/native test targets compiled cleanly (pre-commit commit tree identical to `ef77bde`; device run deferred to US6) |

## 2. Opt-In Real Project Sectioned-Mesh Verification (`Tests/Integration/mesh-sections-optin.ps1`)

Executed into `Saved/Validation/015/us1/optin-run-v10` (pre-commit identical working tree `DirtyFingerprint=64C70AF7DC24BBD5D7B795F87A5937C5F083ECBF4D3D75603DA7C8FEBFA79099`):

| Project | Cooked Payload / Manifest | Checker Preflight & Negative Controls | Live Windows Automation Capture & Inspection |
| --- | --- | --- | --- |
| `Sandbox` (`HouseShell`, `71b70d5a-30b8-49dc-bb48-97cc3c310401`, Level `435840de-a068-4f83-b173-22f4af7622a7`) | Win: `40` assets, `1574 B` `Sandbox/house_shell/mesh.jec`, Manifest SHA-256 `16A794004CB100A5CFDBDB1226E42EEBAAA4A271ADD6FACA8F06DD2969A52B8E`; Android: `40` assets, `1574 B`, Manifest SHA-256 `9FF7A2606567FDB9B386BB7C8EEBEE56648F7401BE33268DBA8FFA37C84CC76D` | Preflight: `worlds=0;levels=6;objects=6;components=5;catalog=40;planPeak=7888;gameplayConstructors=0`. Negative controls (`LegacyShellRejected`, `CorruptHeader`, `UnknownSlotRejected`, `MissingMaterialRejected`): all rejected (`exit=1`, `gameplayConstructors=0`) | `Sandbox-us1.png` (`1280x720`, SHA-256 `CBD1772F2A0398A6828CD53A540E308226B3925D003FF889760BA2DA3B0124F8`), `firstTrianglePresentationMs=2170`, `ordinaryDropped=0`, `criticalDropped=0`. Setup: `usedSlots=3;unusedSlots=2`; Settled: `meshes=1;materials=3;textures=3;claims=1;unusedResidency=0;gpu=16908288`. Visually verified: red wall + right chimney (shared `wall` slot), blue triangular roof (`roof` slot), two separated cyan window quads (disconnected `glass` section) |
| `ContentValidation` (`AssemblyShell`, `4f649258-f969-451e-96b9-e7b7f3110401`, Level `f0909419-44c1-45fd-bfc7-43d8ae9a3253`) | Win: `40` assets, `1752 B` `ContentValidation/assembly_shell/mesh.jec`, Manifest SHA-256 `F8514ED8019B63233CE5195EADBA8235963368B5D384A7DED0D0CBD9697E97B4`; Android: `40` assets, `1752 B`, Manifest SHA-256 `47E38D651983D45009051F3516B39C6E55CC6AAED704B47C962D727798E7A013` | Preflight: `worlds=0;levels=6;objects=6;components=5;catalog=40;planPeak=7888;gameplayConstructors=0`. Negative controls (`LegacyShellRejected`, `CorruptHeader`, `UnknownSlotRejected`, `MissingMaterialRejected`): all rejected (`exit=1`, `gameplayConstructors=0`) | `ContentValidation-us1.png` (`1280x720`, SHA-256 `06586D95038B37C35AF1690099DDB2E317CC16546D28B35653AEAFE367FFC048`), `firstTrianglePresentationMs=2177`, `ordinaryDropped=0`, `criticalDropped=0`. Setup: `usedSlots=3;unusedSlots=2`; Settled: `meshes=1;materials=3;textures=3;claims=1;unusedResidency=0;gpu=16908288`. Visually verified: orange frame pillars + top lintel (shared `frame` slot), green center panel (`panel` slot), two separated pink/magenta square beacons (disconnected `beacon` section) |

## 3. Native Layout, Extraction, and Sharing Witnesses

- **GameFramework layout (`t032-focused-win/Windows-Debug/GameFrameworkTests.log`)**:
  `ComponentRecord=160 B` (`<= 160 B`), `SceneMutationRecord=32 B` (`<= 64 B`), `StaticMeshComponent=3584 B` (`<= 4096 B`), `PlaySessionAdapter=10776 B`, `AdapterRequestedBytes=2862616 B` (`<= 4 MiB`), `PlayMeshSectionsSettings=5252 B`, `PreparedModelRef=80 B`, `PlayModelDesc=64 B`.
- **Runtime / Packet layout (`t032-focused-win/Windows-Debug/RuntimeTests.log`)**:
  `RenderSelectionId=16 B`, `RenderContent=48 B`, `RenderItem=144 B`, `FramePacketPool=784 B`, `StorageBytes=784 B`.
- **World / Renderer / Residency (`WorldTests`, `RendererTests`, `RenderCoreTests`)**:
  - One `RenderItem` extracted per drawable `EntityId` while `None` unbind items stay nondrawable (`WorldTests`: `Sectioned RenderSelectionId and None unbind emit one item per Entity while mixed/partial content rejects`).
  - Complete selection dedup ignores unused slot differences, shares geometry across distinct material selections, retains repeated materials once, and enforces 64-entry ceiling (`RenderCoreTests`: `Complete selections dedup, ignore unused slot differences, share geometry, and retain repeated materials once`).
  - `SceneRenderer` groups by complete selection, suppresses incomplete/held uploads without partial section draws, and renders sorted `DrawIndexed` partition across >128 instances (`RendererTests`: `Sectioned mesh selection renders sorted DrawIndexed ranges across 130 instances and suppresses incomplete loads`).
