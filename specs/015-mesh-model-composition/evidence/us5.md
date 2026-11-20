# Feature 015 — US5 Evidence (Authoring, Cook & Compatibility)

Scope: Phase 7 (`T076`–`T085`) reliable authoring, two-pass opt-in model/Level cooking, pre-publish project codec receipts, compatibility freeze, provenance diagnostics, and failure preservation across Windows and Android targets.

## 1. Clean Source Input Hashes (SHA-256)

| File | SHA-256 |
| --- | --- |
| [Projects/Sandbox/Project.psd1](file:///D:/working/prj/GameEngineNative/JetEngine/Projects/Sandbox/Project.psd1) | `9936AC15B7180660EEDEA500508C49493AC5BC5015862358D28E6ECB69D9130E` |
| [Projects/Sandbox/Content/Models/House.jetmodel](file:///D:/working/prj/GameEngineNative/JetEngine/Projects/Sandbox/Content/Models/House.jetmodel) | `413663434B6B388636379209C36A9DD43516EEFDEDFE9A98D4324E93F70287E1` |
| [Projects/Sandbox/Content/Levels/MeshModelEntry.jetlevel](file:///D:/working/prj/GameEngineNative/JetEngine/Projects/Sandbox/Content/Levels/MeshModelEntry.jetlevel) | `4BB9539DC31D5B49C57508BC4783D0CFE01498C2B5751624F1252CC9BF8910B1` |
| [Projects/ContentValidation/Project.psd1](file:///D:/working/prj/GameEngineNative/JetEngine/Projects/ContentValidation/Project.psd1) | `949827168D24AF873672AE3C74F5EB493A45BD8C0DB96D6CA6463880D5B11245` |
| [Projects/ContentValidation/Content/Models/Assembly.jetmodel](file:///D:/working/prj/GameEngineNative/JetEngine/Projects/ContentValidation/Content/Models/Assembly.jetmodel) | `FA65DE5E8919A9594595B9788B995DF0EACA74E8EA806CC7AD7A5ED91B88F444` |
| [Projects/ContentValidation/Content/Levels/MeshModelEntry.jetlevel](file:///D:/working/prj/GameEngineNative/JetEngine/Projects/ContentValidation/Content/Levels/MeshModelEntry.jetlevel) | `3C7C8AD99A09D939EE56BABC1324BA09A852359088DB5CA9C36917CD0B4BFB01` |

## 2. Verification Runs & Observed Results (By Platform / Profile)

### Windows Host & Native Suites
- **US5 Native Suites** ([t085-win-native](file:///D:/working/prj/GameEngineNative/JetEngine/Saved/Validation/015/us5/t085-win-native/Windows-Debug/report.json)):
  - `AssetFormatTests`: **Passed** (`34/34`, `356 ms`)
  - `SceneFrameworkTests`: **Passed** (`38/38`, `941 ms`) — includes `T055`, `T082` (node/slot/dep/model provenance + `Unsupported` / `CapacityExceeded` / `DataInvalid` codes), `T077` (exact closure & zero eager residency for `unused_nonzero` / `runtimeMaterials`), `T074` layout/pool gates
  - `WorldLevelToolTests`: **Passed** (`39/39`, `6,307 ms`) — includes `T076` (canonicalize/move/duplicate/rollback/v3 rejection), `T079` (`OptInModelLevelRoots` rewrite on move & nested symlink rejection), `T057`, `T063`
- **Default LevelStreaming Zero-Constructor Preflight** (old `v1/v2/v3` frozen default package without opt-in models):
  - `SandboxLevelStreamingContentCheck` ([t085-win-ls-sandbox](file:///D:/working/prj/GameEngineNative/JetEngine/Saved/Validation/015/us5/t085-win-ls-sandbox/Windows-Debug/report.json)): **Passed** (`1/1`, `309 ms`) — `worlds=3;levels=4;objects=3;components=0;catalog=34;planPeak=1280;gameplayConstructors=0`
  - `ContentValidationLevelStreamingContentCheck` ([t085-win-ls-cv](file:///D:/working/prj/GameEngineNative/JetEngine/Saved/Validation/015/us5/t085-win-ls-cv/Windows-Debug/report.json)): **Passed** (`1/1`, `332 ms`) — `worlds=3;levels=4;objects=3;components=0;catalog=34;planPeak=1280;gameplayConstructors=0`
- **Windows Fixtures & Governance** ([t085-win-fixtures-v2](file:///D:/working/prj/GameEngineNative/JetEngine/Saved/Validation/015/us5/t085-win-fixtures-v2/Windows-Debug/report.json)):
  - `MeshModelCooker`: **Passed** (`45,037 ms`)
  - `WorldLevelCooker`: **Passed** (`20,577 ms`)
  - `WorldLevelStartup`: **Passed** (`11,139 ms`)
  - `MeshSectionsOptIn`: **Passed** (`17,464 ms`)
  - `CookedFixtures`: **Passed** (`3,593 ms`) — old `JETCOOK1`/`JETSCENE1` determinism & `JETCOOK3`/`JETMESH2` canonicalization intact
  - `ModuleDependencies`: **Passed** (`34,746 ms`)
  - `GeneratedOutput`: **Passed** (`61,715 ms`)
  - Prior failed attempt retained unedited per evidence rules: [t085-win-fixtures](file:///D:/working/prj/GameEngineNative/JetEngine/Saved/Validation/015/us5/t085-win-fixtures/Windows-Debug/report.json) (caught `StageCookedFixtures.ps1` PowerShell `if` expression syntax error before `t085-win-fixtures-v2`).

### Android Cooker, Staging & MuMu Native Suites
- **Android Cooker Control** ([t085-and-fixtures](file:///D:/working/prj/GameEngineNative/JetEngine/Saved/Validation/015/us5/t085-and-fixtures/Android-Debug/report.json)):
  - `MeshModelCookerAndroid`: **Passed** (`44,644 ms`) — deterministic `LevelStreaming-Android` default freeze, unmodified `Project.psd1` opt-in two-pass + pre-publish `CheckCookedContent` codec receipts, repeat timestamp preservation, corrupt payload rejection, unknown Model v2 / Level v5 / missing `.meta` / interrupted `.previous.tmp` / >63 node cap / shared dependency descriptor conflict rejection preserving prior packages.
- **Android Opt-In Staging & LevelStreaming APK Build**:
  - `StageCookedFixtures.ps1 -Platform Windows -IncludeOptInModels -VerifyCodec` (`t085-optin-win-stage`): `SchemaVersion=2 Profile=LevelStreaming-Windows Assets=43 ModelDocuments=1 ManifestHash=DD289E18A962D57C4E85988475730196DE96F0B4543B6975F615203CC16B381E`
  - `StageCookedFixtures.ps1 -Platform Android -Project Sandbox -IncludeOptInModels -VerifyCodec` (`t085-optin-and-stage-sb`): `SchemaVersion=2 Profile=LevelStreaming-Android Assets=43 ModelDocuments=1 ManifestHash=AD1C942473A82750E36836781A269FD4B006F26A525EF1733CA4779F1AF1E8E1`
  - `StageCookedFixtures.ps1 -Platform Android -Project ContentValidation -IncludeOptInModels -VerifyCodec` (`t085-optin-and-stage-cv`): `SchemaVersion=2 Profile=LevelStreaming-Android Assets=43 ModelDocuments=1 ManifestHash=6C402C92F95C721A0EB9515B5C320825DC58DEF0B036FDCC783E49CB0ACB47F2`
  - `BuildJetEngineAndroid.ps1 -Configuration Debug -Project Sandbox -CompositionProfile LevelStreaming -IncludeOptInModels -SkipPrerequisites`: `JetEngineSandbox.apk` (`11,862,405 B`) packaged `assets/Cooked/manifest.json` (`SchemaVersion=2`, `Profile=LevelStreaming-Android`, `Assets=43`, `ModelDocuments=1`).
- **MuMu Android Native Suites (`127.0.0.1:7555`, `ASUS_AI2201_A`, NDK r21e)** ([t085-and-native](file:///D:/working/prj/GameEngineNative/JetEngine/Saved/Validation/015/us5/t085-and-native/Android-Debug/report.json)):
  - `AssetFormatTests`: **Passed** (`34/34`, `305 ms`)
  - `SceneFrameworkTests`: **Passed** (`38/38`, `1,461 ms`; `TransientDispose planBeforeFinish=3536 planAfterFinishRetainedStore=3248`)

## 3. Repeat Determinism, Codec Receipts & Failure-Preserved Behavior
- `CookLevelStreamingContent.ps1` now enforces exact shared dependency sequence equality (`@($prior.Dependencies)` vs `@($asset.Dependencies)`) without sorting over differing dependency orders/multiplicities, accepts opt-in `-IncludeOptInModels`, and binds pre-publish real project codec checks (`-VerifyCodec`, `-CodecReceiptPath`) with `gameplayConstructors=0` before publishing staged outputs over prior packages.
- `mesh-model-cooker.ps1` verified on both `Windows` (`t085-win-fixtures-v2`) and `Android` (`t085-and-fixtures`):
  - No-flag `WorldLevelTool new-level` defaults to schema `2`; `JETSCENE1` bytes match across clean runs (`LegacyCliAndJetScene1Determinism`).
  - Default `Sandbox` / `ContentValidation` `LevelStreaming` packages contain zero `ModelDocument` (`Kind=6`) assets (`Assets=34`) and retain identical hashes and UTC timestamps on repeat runs (`DefaultRepeat`).
  - Opt-in `Sandbox` / `ContentValidation` packages contain `43` catalog entries and `ModelDocuments=1` with unmodified `Project.psd1`, identical hashes and UTC timestamps on repeat runs (`OptInRepeat`), and matching `ManifestHash` / `GameplayConstructors=0` codec receipts.
  - Failed pre-publish / cook runs (Model v2, Level v5, missing `.jetmodel.meta`, interrupted `.previous.tmp`, >63 model nodes, conflicting shared dependency descriptor) all failed cleanly before publish while keeping every existing destination file hash and UTC timestamp untouched.

## 4. Open Scope / Next Phase
- US5 exit (`T076`–`T085`) is verified complete; full multi-instance 100-cycle production probes, Windows/MuMu visual capture inspection, full validation matrix, quickstart clean-cache run, and closure remain scoped to Phase 8 (`T086`–`T099`) and Phase 9 (`T100`–`T105`).
