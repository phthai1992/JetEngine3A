# Feature 015 Platform Verification Matrix (`T091`, `T093`, `T094`)

Scope: Applicable Windows MSVC x64 and Android Clang ARM64 (selected MuMu `127.0.0.1:7555`, `ASUS_AI2201_A`, Android API `35`, `arm64-v8a` via `libnb.so`, ADB server port `5037`) native suites, compile contracts, fixture controls, and production opt-in runs across `Legacy`, `PlayObjects`, and `LevelStreaming` profiles.

Source commit during US6 acceptance runs: `ef77bde646ac2fb4f6c538b5ea741c185c63ac97` (`Docs/Validation/resource-budgets.md` SHA-256 `1F78A3FCA47050BFC2BBF20265A543FAE1947278EDF8AFDC94C042FB9F665C34` prior to Phase 9 doc reconciliation; see Phase 9 `T104` re-verification records after doc finalization).

## 1. Registration Inventory (`T091`)

Registered in [JetEngineValidation.psd1](../../../Tests/Validation/JetEngineValidation.psd1):
- Fixture checks: `MeshModelCooker`, `MeshModelCookerAndroid`, `MeshModelWindowsEvidence`, `MeshModelAndroidEvidence`, `MeshSectionsOptIn`, alongside all existing `WorldLevel*`, `ModuleDocumentation`, `Foundation`, `Vocabulary`, `Governance`, `GeneratedOutput`, `ModuleDependencies`, `EvidenceProtocol`, `CookedFixtures`, `AndroidGpuPreset`, `AndroidPrerequisites`, and `AndroidPackage`.
- Native & probe compile tests: [SandboxMeshModelProbeTests.cpp](../../../Projects/Sandbox/Source/Sandbox/Tests/SandboxMeshModelProbeTests.cpp), [ContentValidationMeshModelProbeTests.cpp](../../../Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationMeshModelProbeTests.cpp), and ordinary compile contracts under `Tests/Contracts/` (`gameplay-invalid-mesh-model-native.cpp`, `gameplay-invalid-mesh-model-provider.cpp`, `gameplay-invalid-mesh-slot-access.cpp`).

## 2. Windows Native & Fixture Matrix (`T093`, `T091`)

All builds ran sequentially with no shared-build mutation across configurations:

| Leg / Selection | Output Directory | Status | Observed Suites & Checks |
| --- | --- | --- | --- |
| Windows / Debug / `LevelStreaming` (`Sandbox` + `ContentValidation` host targets) | `Saved/Validation/015/us6/t093-win-ls-debug` | `Passed` (`176,103 ms`) | `AssetFormatTests` `34/34`; `SceneFrameworkTests` `38/38`; `WorldLevelToolTests` `39/39`; `GameFrameworkTests` `232/232`; `RuntimeTests` `155/155`; `CombinedTests` `227/227`; `HeadlessHostTests` `5/5`; `FoundationHostTests` `67/67`; `SandboxLevelEntryHost` `4/4`; `ContentValidationLevelEntryHost` `4/4`; `SandboxLevelStreamingContentCheck` `1/1`; `ContentValidationLevelStreamingContentCheck` `1/1` |
| Windows / Debug / `Legacy` (`Sandbox`) | `Saved/Validation/015/us6/t093-win-legacy-debug` | `Passed` (`109,849 ms`) | `SandboxLevelEntry` `2/2`; `SandboxLevelEntryHost` `4/4`; `CombinedTests` `227/227`; `HeadlessHostTests` `5/5`; `FoundationHostTests` `67/67` |
| Windows / Debug / `PlayObjects` (`Sandbox`) | `Saved/Validation/015/us6/t093-win-po-debug` | `Passed` (`129,013 ms`) | `SandboxLevelEntry` `2/2`; `SandboxLevelEntryHost` `4/4`; `CombinedTests` `227/227`; `HeadlessHostTests` `5/5`; `FoundationHostTests` `67/67` |
| Windows / Release / `LevelStreaming` (`Sandbox`) | `Saved/Validation/015/us6/t091-win-rel` | `Passed` (`286,048 ms`) | `object-contracts` (incl. 3 Feature 015 negative compile contracts `exit=2`), `compiler-includes`, `CombinedTests` `216/216`, `FoundationHostTests` `67/67`, `prototype-cook` `7/7` |
| Windows / Debug / Full Fixtures | `Saved/Validation/015/us6/t092-win-fixtures` | `Passed` (`248,062 ms`) | `14/14` fixture checks passed (`MeshModelCooker`, `MeshModelWindowsEvidence`, `MeshModelAndroidEvidence`, `WorldLevelCooker`, `WorldLevelStartup`, `MeshSectionsOptIn`, `ModuleDocumentation`, `Foundation`, `Vocabulary`, `Governance`, `GeneratedOutput`, `ModuleDependencies`, `EvidenceProtocol`, `CookedFixtures`) |

## 3. Android (Selected MuMu) Native & Fixture Matrix (`T094`)

| Leg / Selection | Output Directory | Status | Observed Suites & Checks |
| --- | --- | --- | --- |
| Android / Debug / `LevelStreaming` (`arm64-v8a` on `127.0.0.1:7555`) | `Saved/Validation/015/us6/t093-and-ls-debug` | `Passed` (`276,496 ms`) | Android Clang `object-contracts` (`exit=1` negative compile contracts), `compiler-includes`, `AssetFormatTests` `34/34`; `SceneFrameworkTests` `38/38`; `GameFrameworkTests` `232/232`; `RuntimeTests` `144/144`; `CombinedTests` `216/216`; `HeadlessHostTests` `5/5`; `FoundationHostTests` `64/64`; `package` check |
| Android / Debug / Full Fixtures | `Saved/Validation/015/us6/t092-and-fixtures` | `Passed` (`64,895 ms`) | `4/4` Android fixture checks (`MeshModelCookerAndroid`, `AndroidGpuPreset`, `AndroidPrerequisites`, `AndroidPackage`) |

## 4. Production App Runs, Post-Doc Closure Verification (`T104`) & Explicit Scope Limits

- Windows D3D12 Debug (`Sandbox` + `ContentValidation`): `Passed` (`Saved/Validation/015/us6/t095-win-prod-v4`); post-doc hash-matched re-run (`ProfileHash = CDAE24DF...C33D4938`) `Passed` in `Saved/Validation/015/closure/t104-win-prod`. Prior attempts (`t095-win-prod`, `v2`, `v3`) and Release probe check (`t095-win-rel-inconc` -> `Inconclusive`) are preserved unedited in [production.md](production.md).
- Android Vulkan MuMu Debug (`Sandbox` `t096-mumu-sb-v4` + `ContentValidation` `t096-mumu-cv-v2`): `Passed`; post-doc hash-matched re-runs `Passed` in `Saved/Validation/015/closure/t104-mumu-sb` & `t104-mumu-cv` (`ProfileHash = CDAE24DF...C33D4938`). Prior attempts and Release probe check (`t096-mumu-rel-inconc` -> `Inconclusive`) are preserved unedited.
- Post-doc Windows Fixtures (`t104-fixtures`, `-Fresh`): `10/10` (`MeshModelCooker`, `MeshModelWindowsEvidence`, `MeshModelAndroidEvidence`, `ModuleDocumentation`, `Foundation`, `Vocabulary`, `Governance`, `GeneratedOutput`, `ModuleDependencies`, `EvidenceProtocol`) `Passed` in `204,896 ms`.
- **Physical ARM64 / OS-native `TERM_WINDOW` / `INIT_WINDOW` / thermal / FPS / TSan**: Not run in Feature 015 (`Deferred` / `Unexecuted` per Session 2026-11-12 scope decision; MuMu emulator runs prove emulator compatibility only).
