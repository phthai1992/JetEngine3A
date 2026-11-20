# Feature 015 Quickstart Verification (`T098`)

Scope: Clean-cache reproducibility of [quickstart.md](../quickstart.md) for both `Sandbox` and `ContentValidation`, Windows and Android, plus authoring a distinct `.jetmodel` and Level semantic v4 asset via public CLI tooling (`JetEngineWorldLevelTool.exe` `new-model`, `new-level --schema 4`, `validate`, and [CookLevelStreamingContent.ps1](../../../Scripts/Build/CookLevelStreamingContent.ps1)) without any engine source modifications.

## Observed Execution Summary

All commands executed against clean isolated output directories beneath `Saved/Validation/015/us6/t098-quickstart` (never borrowing prior cooked directories):

| Step | Project / Platform | Options | Elapsed (ms) | Catalog / `kind=6` | Codec Preflight (`gameplayConstructors`) | Manifest SHA-256 |
| --- | --- | --- | ---: | --- | --- | --- |
| Default baseline | `Sandbox` / Windows | Default (no `-IncludeOptInModels`) | `2335` | `33` assets, `0` models (`kind=6`) | N/A (`models` excluded) | `D4E803F03C721D44D352AE4949FE8FE995C5EBC0185570BAFA4107B58FC1BDFF` |
| Opt-in cold cook | `Sandbox` / Windows | `-IncludeOptInModels -VerifyCodec` | `2919` | `45` assets, `1` model (`kind=6`) | `SandboxLevelStreamingContentCheck` `1/1`, `levels=10;objects=18;components=49;catalog=45;planPeak=102816;gameplayConstructors=0` | `AF56E30DF48C1929BAAA9F487C742237BBA276AA926A93BCC2233B9D917E972B` |
| Opt-in repeat cook | `Sandbox` / Windows | Repeat clean invocation into same `-IncludeOptInModels -VerifyCodec` target | `3025` | `45` assets, `1` model | Exact hash equality (`receiptMatch = True`) | `AF56E30DF48C1929BAAA9F487C742237BBA276AA926A93BCC2233B9D917E972B` |
| Opt-in Android | `ContentValidation` / Android | `-IncludeOptInModels -VerifyCodec` | `3110` | `45` assets, `1` model (`kind=6`) | `ContentValidationLevelStreamingContentCheck` `1/1`, `levels=10;objects=18;components=49;catalog=45;planPeak=102848;gameplayConstructors=0` | `B081ADDCFAA94FF6F8034364545E7F543DC317871EA290B5CA94D0ECD4E0FD69` |
| Isolated custom model + v4 Level | `Sandbox` copy / Windows | `new-model` (`Content/Models/QuickstartTower.jetmodel`) + `new-level --schema 4` (`Content/Levels/QuickstartLevel.jetlevel`) + `validate` + opt-in cook | `2959` | `47` assets, `2` models (`kind=6`) | `SandboxLevelStreamingContentCheck` `1/1`, `levels=11;objects=18;components=49;catalog=47;planPeak=102816;gameplayConstructors=0` | `18758A7BF891BAB46F881B8748256D7A79B54CBC49F2C440A445F9E510A392DA` |

## Reproducible Authoring Sequence Verified

1. Build host tooling via [BuildWorldLevelTool.ps1](../../../Scripts/Build/BuildWorldLevelTool.ps1).
2. Scaffold a valid model (`new-model --project-root <proj> --path Content/Models/QuickstartTower.jetmodel --name "Quickstart Tower"`) and a schema-4 Level (`new-level --project-root <proj> --path Content/Levels/QuickstartLevel.jetlevel --name "Quickstart Level" --schema 4`).
3. Validate the isolated project with `validate --project-root <proj>`, register `Content/Models/QuickstartTower.jetmodel` in `preparedModels` on `QuickstartLevel.jetlevel`, and register `Content/Levels/QuickstartLevel.jetlevel` in `Project.psd1`.
4. Cook with `-IncludeOptInModels -VerifyCodec` and inspect the emitted `manifest.json` (`PackageSchemaVersion = 2`) and codec receipt (`gameplayConstructors = 0`), confirming `manifestDef != manifestOpt != manifestAuth` and repeat Windows cold/warm determinism (`manifestOpt` identical across both runs).

## Artifacts

- Clean-cache outputs and receipts: `Saved/Validation/015/us6/t098-quickstart/{sb-win-receipt1.json,sb-win-receipt2.json,cv-and-receipt.json,authored-receipt.json}`.
- Corresponding runtime spawn/override/unload/shutdown repeatability for both projects on Windows D3D12 and MuMu Vulkan is verified in [production.md](production.md) and [visual-observations.md](visual-observations.md).
