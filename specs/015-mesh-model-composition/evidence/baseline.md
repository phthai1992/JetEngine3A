# Feature 015 Pre-Implementation Baseline

**Feature**: `015-mesh-model-composition`
**Recorded**: 2026-11-14
**Baseline Revision**: `416f5f0c528cae080477bb96db52ae1717026a3b`
**Status**: Captured (`T001` baseline; not runtime acceptance of Feature 015 behavior)

## 1. Source, Profile, and Toolchain Inputs

Captured from clean `HEAD` `416f5f0c528cae080477bb96db52ae1717026a3b` into [baseline-inputs.json](../../../Saved/Validation/015/baseline/baseline-inputs.json) (ignored output) before adding Feature 015 evidence files:

| Input | Value / SHA-256 |
| --- | --- |
| `Revision` | `416f5f0c528cae080477bb96db52ae1717026a3b` |
| `BuildFingerprint` | `CED7ECECBBEA4530C4F9DF1FE5CF03962587C920F9FFE9F9BC4B99D5A384E00C` |
| Initial Clean `DirtyFingerprint` | `E3B0C44298FC1C149AFBF4C8996FB92427AE41E4649B934CA495991B7852B855` |
| Post-`T002` `DirtyFingerprint` | `4F71DB24602BAB3CDEA0882263AD9BA41ED26ECD4F17931BB138C2080378E833` |
| `Spec015` ([spec.md](../spec.md)) | `AA609901E7E814C726B94576EF8D8D469877865D3D440B3D40AB4E836C33E8F2` |
| `Plan015` ([plan.md](../plan.md)) | `8BC9AE271A8D3C80A530EA55C05A7D7D181FBF1FF4EEAF808F8D3A9F6B522A9F` |
| `Tasks015` ([tasks.md](../tasks.md)) | `223A90BE7CFF59DFB83E186CD91B38A40B5FF17D88E3FB9A33CCC242FA9ABA75` |
| `Adr0028` ([0028-mesh-sections-and-model-composition.md](../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md)) | `DC969FE77E815903B88DF03AFF9370E9DD6C1F69BCAC90ACDB0DC12CCFC61E0B` |
| `ResourceBudgets` ([resource-budgets.md](../../../Docs/Validation/resource-budgets.md)) | `1F78A3FCA47050BFC2BBF20265A543FAE1947278EDF8AFDC94C042FB9F665C34` |
| `ModulesCatalog` ([JetEngineModules.psd1](../../../Scripts/Build/JetEngineModules.psd1)) | `D338B3BA260585EA4E75953FA0E34B144CFCB24048C31AF4CDAD501A3053D3C7` |
| `ValidationInventory` ([JetEngineValidation.psd1](../../../Tests/Validation/JetEngineValidation.psd1)) | `DD114180F5EF4DC0EE21CFB622C5AECCE27E45AD498E3630210F358A2822F26F` |
| `WindowsToolchainKey` | `A978DC78DE80CDD933A810716AF8A609E9A21C1A33F210EF68C7CF14597D43A4` |
| `AndroidToolchainKey` | `54C88FBB300DE88ECFEBE0ED791460C89F06034F031739E2CC5F19372DABC054` |

Recorded Windows toolchain report details (`Windows-Debug/report.json`):
- Compiler: `C:\Program Files\Microsoft Visual Studio\18\Community\VC\Tools\MSVC\14.29.30133\bin\HostX64\x64\cl.exe` (`19.29.30159.0 built by: cloudtest`, toolset `v142`)
- MSBuild: `C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe` (`18.11.1.51303`)

## 2. Supported Validation `-List` Inventories

Saved raw `-List` outputs under `Saved/Validation/015/baseline/lists/`:
- [matrix-all.txt](../../../Saved/Validation/015/baseline/lists/matrix-all.txt) (`32` cells):
  - `Windows-*`: `18` build/validation cells across `Legacy`, `PlayObjects`, `LevelStreaming` x `Debug`, `Release`, `Automation` x `Sandbox`, `ContentValidation`, plus `Windows-Fixtures` (`19` total Windows matrix selections).
  - `Android-*`: `12` build/validation cells across `Legacy`, `PlayObjects`, `LevelStreaming` x `Debug`, `Release` x `Sandbox`, `ContentValidation`, plus `Android-Fixtures` (`13` total Android matrix selections).
- [fixtures-all.txt](../../../Saved/Validation/015/baseline/lists/fixtures-all.txt) (`43` fixture checks): `22` `Windows/Fixtures/*` + `21` `Android/Fixtures/*`.
- [native-levelstreaming-sandbox.txt](../../../Saved/Validation/015/baseline/lists/native-levelstreaming-sandbox.txt) (`54` native entries): `27` Windows + `27` Android native suite entries for `LevelStreaming` / `Sandbox`.

## 3. Golden Compatibility Vectors (`JETSCENE1`, `JETCOOK1`/`JETCOOK2`, `Level-v1..v3`)

| Project | Artifact | Size / Schema / IDs | SHA-256 |
| --- | --- | --- | --- |
| `Sandbox` | [Scene.jetsrc](../../../Projects/Sandbox/Content/Source/Scene.jetsrc) | `325 B`, `JETSCENE1` | `046FE052A2F1C75498B5CEB0C264081E8973A5158196D416F4E114E8FF689C76` |
| `Sandbox` | [Scene.psd1](../../../Projects/Sandbox/Content/Fixtures/Scene.psd1) | `MeshId=71b70d5a-30b8-49dc-bb48-97cc3c300001`, `TextureId=71b70d5a-30b8-49dc-bb48-97cc3c300002`, `MaterialId=71b70d5a-30b8-49dc-bb48-97cc3c300003` | `E64778387086EFA19E0EB9A7664A3F183E03408375EEB24E5413BC4236FE9158` |
| `Sandbox` | [Common.jetlevel](../../../Projects/Sandbox/Content/Levels/Common.jetlevel) | `371 B`, `version = 1`, `id=2eba226f-5fd7-4d1f-8314-5ea9f8c13fd8` | `2481B0493DA0A403F74EAAE40F18D798070C0628A4D50D9418F8E4B26F1BE596` |
| `Sandbox` | [DefaultEntry.jetlevel](../../../Projects/Sandbox/Content/Levels/DefaultEntry.jetlevel) | `569 B`, `version = 2`, `id=2eba226f-5fd7-4d1f-8314-5ea9f8c13fd8` | `C9C4D969AF5A57B810A6D99973599104B0A64E3E01F17027A0B79C16C8FA76F8` |
| `Sandbox` | [AlternateEntry.jetlevel](../../../Projects/Sandbox/Content/Levels/AlternateEntry.jetlevel) | `571 B`, `version = 2`, `id=2eba226f-5fd7-4d1f-8314-5ea9f8c13fd8` | `0118709A5DDCA210B9E5CF624F8005867493EE517696F9F303A21E69288A2AFB` |
| `Sandbox` | [Resources.jetlevel](../../../Projects/Sandbox/Content/Levels/Resources.jetlevel) | `1155 B`, `version = 1` | `0DDF7B561281A97C439E77D9CC96BD4F12DC645853BC6A0B833C7A81C553CB38` |
| `Sandbox` | [ResourcesEntry.jetlevel](../../../Projects/Sandbox/Content/Levels/ResourcesEntry.jetlevel) | `1286 B`, `version = 2` | `8DBE404AA7830D5C6922CE8BF2988D32AEE480000684C2DD0F475DE86B980E74` |
| `Sandbox` | [RoomA.jetlevel](../../../Projects/Sandbox/Content/Levels/RoomA.jetlevel) | `536 B`, `version = 1`, `id=d44873ce-3a3c-42e2-911c-b64f82f6676a` | `9A378A78D2026DF589819F2754B4A9700D973215CA98EBDFD6638F1E031D46E3` |
| `Sandbox` | [RoomB.jetlevel](../../../Projects/Sandbox/Content/Levels/RoomB.jetlevel) | `540 B`, `version = 1`, `id=fe43e22a-e199-4df8-a1ed-4619c58ff8ed` | `2E975B64D3EA10C9112313D9CDFBA021EF27B047E85C17EF1FA06B6FCB3FAF2A` |
| `Sandbox` | [ComponentsEntry.jetlevel](../../../Projects/Sandbox/Content/Levels/ComponentsEntry.jetlevel) | `1043 B`, `version = 3`, `id=ea642127-92ea-40cf-90ef-71a39936a901` (`health`, `camera`, `mount`) | `C31CD3FC821360E2CB5C48F15BC2617D9B3EA3318077B067C3E0804D3025BBAE` |
| `Sandbox` | [WorldLevelPrototype.toml](../../../Projects/Sandbox/Content/Fixtures/WorldLevelPrototype.toml) | `336 B` | `9C0F0D23E6BB981622C826C85F9069E3D65B8A9FDE70BC02CCEEAE5C27FEA51B` |
| `ContentValidation` | [Scene.jetsrc](../../../Projects/ContentValidation/Content/Source/Scene.jetsrc) | `354 B`, `JETSCENE1` | `EE6A0544F4387E6FA0D1B39ADFEE4FEDF77A289C73465274FFA414752BE00FCE` |
| `ContentValidation` | [Scene.psd1](../../../Projects/ContentValidation/Content/Fixtures/Scene.psd1) | `MeshId=4f649258-f969-451e-96b9-e7b7f3100001`, `TextureId=4f649258-f969-451e-96b9-e7b7f3100002`, `MaterialId=4f649258-f969-451e-96b9-e7b7f3100003` | `D5325D71E4772A815F008E18AE93C78D61C620A0CB74470E37704022ECF69F99` |
| `ContentValidation` | [Common.jetlevel](../../../Projects/ContentValidation/Content/Levels/Common.jetlevel) | `371 B`, `version = 1`, `id=41e56f2a-bf36-485b-83fc-845f2417d4b5` | `1BE361C732868B313469A9016D67D84DA7EE8D262C633677BEEB7ACC73F31EA5` |
| `ContentValidation` | [DefaultEntry.jetlevel](../../../Projects/ContentValidation/Content/Levels/DefaultEntry.jetlevel) | `569 B`, `version = 2`, `id=41e56f2a-bf36-485b-83fc-845f2417d4b5` | `3E59D383C98C6AF4FCAB188185CD8DEAC0F74010E794E2973ED9186502108B59` |
| `ContentValidation` | [AlternateEntry.jetlevel](../../../Projects/ContentValidation/Content/Levels/AlternateEntry.jetlevel) | `571 B`, `version = 2`, `id=41e56f2a-bf36-485b-83fc-845f2417d4b5` | `929E323835277E87777271F7542A2F34264E6C20B9AD5C4DB6316E02E231535F` |
| `ContentValidation` | [Resources.jetlevel](../../../Projects/ContentValidation/Content/Levels/Resources.jetlevel) | `1155 B`, `version = 1` | `FA054B3B9CEE5E225C48E79D8574EC851B4BA1CD7291A4A0F3C6F9368FB33BBE` |
| `ContentValidation` | [ResourcesEntry.jetlevel](../../../Projects/ContentValidation/Content/Levels/ResourcesEntry.jetlevel) | `1286 B`, `version = 2` | `355300319FA48AF19DE55F93DBBE16E78C8F4FEB6A6CFF4AFE9B79D79098881A` |
| `ContentValidation` | [RoomA.jetlevel](../../../Projects/ContentValidation/Content/Levels/RoomA.jetlevel) | `537 B`, `version = 1`, `id=1cad96cb-7c95-42c1-889a-af1fa101c8ab` | `9DC591AC15E329B194861459B90891DA92C81EB9FAAC74B6A737FB6358266E81` |
| `ContentValidation` | [RoomB.jetlevel](../../../Projects/ContentValidation/Content/Levels/RoomB.jetlevel) | `542 B`, `version = 1`, `id=57813e1b-62dc-4670-a008-dadf00189772` | `EC2D8111C81B87266810343912845C3D6173AACC21FCDD0FB76E86014A717A50` |
| `ContentValidation` | [ComponentsEntry.jetlevel](../../../Projects/ContentValidation/Content/Levels/ComponentsEntry.jetlevel) | `1076 B`, `version = 3`, `id=ea642127-92ea-40cf-90ef-71a39936a902` (`lifetime`, `camera`, `mount`) | `C7FD1FF1A42B2DD754E4BC9BC8F76F4638F95C702716AD00CB1B936F7ED1D8C6` |

Baseline cooker fixture observations:
- `Tests/Content/test-cooked-fixtures.ps1`: Passed (`[PASS] cooked fixtures: deterministic bytes, independent keys, dependency invalidation and duplicate identities`).
- `Tests/Integration/world-level-cooker.ps1`: Passed (`Sandbox` `34` assets / `2` shaders / `3` roots / `AcceptedManifestHash=EA6C25BD73E47B3B7A67A5EF0EF2F210C38E4A1465E630C4C27F3FFF509EB5A2`; `ContentValidation` `34` assets / `2` shaders / `3` roots / `AcceptedManifestHash=3E83A9CED3F979B66C20F567575DF33740B9F48DF6F9DA6E2AEC01FFE1F41E6D4`; `WorldLevelWireOracle.py` `7 definitions, 34 catalog entries, 2 shaders` on both projects).
- `Tests/Integration/level-centric-cooker.ps1`: Passed (`Sandbox` `ManifestHash=D7DAA6EE31918EA103164980DDADE01A3590FE7D50A5D1F35A6E2CC258933991`; `ContentValidation` `ManifestHash=10FF8EEFEDC9B0B77F649FF0F8C8A97C6C539656CF97956FD2C3E8B5F0BB86`; `12` build graphs `Passed`).

## 4. Baseline Governance, Documentation, and Native Suites

- **Documentation verification** ([doc-verify.json](../../../Saved/Validation/015/baseline/doc-verify.json)): `388` documents scanned, `errors: []`, `missing: []`.
- **Documentation unit tests**: `python -m unittest discover -s Tests/Documentation -p 'test_*.py'` -> `Ran 21 tests in 0.002s`, `OK`.
- **Governance & boundary fixtures** (`Saved/Validation/015/baseline/governance-fixtures/Windows-Debug/`, `governance-fixtures-rest/`):
  - `ModuleDocumentation`: Passed (`18` module documentation contracts).
  - `Foundation`: Passed (fixture + repository tests).
  - `Vocabulary`: Passed (fixture + `69` files across `4` roots).
  - `Governance`: Passed (Forge math governance validation).
  - `ModuleDependencies` (Windows `34461 ms` + Android `31528 ms`, `39` fixtures): Passed (`18` modules; Windows `43` targets / `26` suites / `366` files / `1767` includes; Android `35` targets / `19` suites / `346` files / `1642` includes).
- **Generated output & composition isolation** (`Tests/Architecture/verify-generated-output.ps1` with `-InputFormat None`): Exit `0`, passed git-ignored tracking (`fe50d48ac23eaf86de9a7242cdd2c89230411595e76f0e9f299a5014197bd19d`), deterministic Windows (`45` projects) & Android generation/staging, and `4/4` isolated composition checks (`Windows/Sandbox`, `Windows/ContentValidation`, `Android/Sandbox`, `Android/ContentValidation`).
  - *Execution note*: Under non-EOF redirected stdin in headless tool shells, Windows PowerShell 5.1 child invocations (`powershell.exe -File ...`) of `[CmdletBinding()]` scripts (`prepare-level-entry-prototypes.ps1`, `verify-generated-output.ps1`) block on stdin unless invoked with `-InputFormat None` / `< NUL` stdin EOF.
- **Native Windows Debug `LevelStreaming` / `Sandbox`** ([report.json](../../../Saved/Validation/015/baseline/native-windows-levelstreaming-debug/Windows-Debug/report.json)): `Status=Passed` (`279966 ms`), `26` executed suites passed + `1` `NotApplicable` (`CoreMathTests`):
  - `AssetFormatTests` (`28/28`), `CombinedTests` (`217/217`), `ContentValidationLevelEntry` (`2/2`), `ContentValidationLevelEntryHost` (`4/4`), `ContentValidationLevelPrototypeSetup` (`3/3`), `ContentValidationLevelStreamingContentCheck` (`1/1`), `ContentValidationPrototypeHostParser` (`7/7`), `ForgeBackendTests` (`9/9`), `ForgeRetirementTests` (`24/24`), `FoundationHostTests` (`67/67`), `GameFrameworkPublicContract` (compile `Exit=0`), `GameFrameworkTests` (`217/217`), `HeadlessHostTests` (`5/5`), `ObjectRuntimeTests` (`56/56`), `PublicContract` (compile `Exit=0`), `RenderCoreTests` (`18/18`), `RendererTests` (`15/15`), `RuntimeTests` (`149/149`), `SandboxLevelEntry` (`2/2`), `SandboxLevelEntryHost` (`4/4`), `SandboxLevelPrototypeSetup` (`3/3`), `SandboxLevelStreamingContentCheck` (`1/1`), `SandboxPrototypeHostParser` (`7/7`), `SceneFrameworkTests` (`25/25`), `WorldLevelToolTests` (`29/29`), `WorldTests` (`61/61`).
