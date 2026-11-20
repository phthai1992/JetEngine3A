# Feature 015 Production App Evidence (`T095`, `T096`, `T097`)

Scope: Real cooked production app execution (`12` model instances across two Levels — `6` in `ModelsEntry` (`Main`), `6` in `ModelsStream` (`Stream`) — `4` nodes per model, `100` settled stream/unload/reload/trim cycles, fixed-watermark GPU completion drain, host surface reload, and certified shutdown) for both `Sandbox` and `ContentValidation` on Windows D3D12 and selected MuMu Android Vulkan.

Feature 014 (`ComponentEvidence`) remains untouched and separate (`MeshModelProduction` / `MeshModel.Probe`).

## 1. Preserved Historical Attempts (Failed / Inconclusive)

All non-passing attempts remain preserved unedited under `Saved/Validation/015/us6/`:

| Attempt Directory | Platform / Project / Config | Outcome | Exact Recorded Error / Cause |
| --- | --- | --- | --- |
| `t095-win-prod` | Windows / `All` / Debug | `Inconclusive` | `[MeshModel.Timeout]` before increasing `HoldVisualCapture` hold budget (`< 900` -> `< 4500`) and fixing `WaitMainReady`/`ModelsEntry` behavior component schema |
| `t095-win-prod-v2` | Windows / `All` / Debug | `Failed` | `[MeshModel.Evidence.LogLoss]` (`ordinary=3354;critical=0` / `3409;critical=0`) prior to routing `MeshModelProbe` ordinary context parts away from the 1024-entry Core critical ring in `EngineRuntime` |
| `t095-win-prod-v3` | Windows / `All` / Debug | `Failed` | `[MeshModel.Capture]` Automation capture exited early prior to passing `--no-auto-exit` & staging `Common_3/Scripts/*.lua` |
| `t095-win-rel-inconc` | Windows / `Sandbox` / Release | `Inconclusive` | `[MeshModel.Production.Configuration] Release disables Debug-only mesh-model probe selection; use Debug.` |
| `t096-mumu-sb` | Android MuMu / `Sandbox` / Debug | `Failed` | `[Build.ExternalNativeBuild]` Clang `-Wformat-security` on zero-arg `Emit` (fixed by splitting 0-arg overload) |
| `t096-mumu-sb-v2`, `t096-mumu-cv` | Android MuMu / Debug | `Failed` | `[MeshModel.ADB]` daemon not connected to `127.0.0.1:7555` before launching runner |
| `t096-mumu-sb-v3` | Android MuMu / `Sandbox` / Debug | `Failed` | PNG decode OOM from `adb exec-out screencap -p` text warning prefix on multi-display MuMu |
| `t096-mumu-rel-inconc` | Android MuMu / `Sandbox` / Release | `Inconclusive` | `[MeshModel.Production.Configuration] Release disables Debug-only mesh-model probe and logcat instrumentation.` |

## 2. Passing US6 Production Runs (Pre-Phase-9 Doc Reconciliation)

Resource profile hash during these runs: `1F78A3FCA47050BFC2BBF20265A543FAE1947278EDF8AFDC94C042FB9F665C34`.

### A. Windows D3D12 (`t095-win-prod-v4`)

Source fingerprint: Revision `ef77bde646ac2fb4f6c538b5ea741c185c63ac97`, `DirtyFingerprint` `092B269590067F5FBD0232307875B92D907F383D15A2F758B5D7471545E24A13`, `SourceFrozen = true`.

| Metric / Witness | `Sandbox` (`t095-win-prod-v4/Sandbox`) | `ContentValidation` (`t095-win-prod-v4/ContentValidation`) |
| --- | --- | --- |
| Status / Config | `Passed` (`Debug` instrumentation + `Automation` capture) | `Passed` (`Debug` instrumentation + `Automation` capture) |
| Debug Exe SHA-256 | `BB0EF0DC247D8801183DD532C74026D6F7DD2FE48F20FFB44A59B604F56E7845` | `44E1695D96120E61EF89B2F6A2A79641F43A8FE96134448A9647E68BE76CDD2F` |
| Cooked Manifest / Receipt | `AF56E30DF48C1929...917E972B`, `45` assets, `gameplayConstructors=0` | `87638660E827596B...055C114F`, `45` assets, `gameplayConstructors=0` |
| Model Counts / Cycles | `12` instances, `4` nodes/model, `100` settled cycles | `12` instances, `4` nodes/model, `100` settled cycles |
| Baseline -> End (`Play`) | `BaselineComponents=35`, `EndComponents=35`, `BaselineTuples=6`, `OwnerHookReplays=0`, `UnusedSlotResidency=0` | `BaselineComponents=35`, `EndComponents=35`, `BaselineTuples=6`, `OwnerHookReplays=0`, `UnusedSlotResidency=0` |
| Plan / Metadata Watermark | `planCurrent=9256`, `planPeak=103016`, `frameworkMetadata=3138504`, `nativeBytes=0` at `Closed` | `planCurrent=9256`, `planPeak=103048`, `frameworkMetadata=3138504`, `nativeBytes=0` at `Closed` |
| Rendering / GPU Drain | `SurfaceGenerations=["2","1"]`, `DrainTargetSubmitted=1403`, end `submitted=1789 / completed=1788`, `gpuPeak=26279936`, `cpuUploadPeak=9502720` | `DrainTargetSubmitted=1476`, end `submitted=1789 / completed=1788`, `gpuPeak=26279936`, `cpuUploadPeak=9502720` |
| Core Retention (`entry-lifecycle.json`) | `criticalAccepted=140`, `criticalDropped=0`, `criticalTruncated=0`, `diagnosticsInconclusive=false` | `criticalAccepted=140`, `criticalDropped=0`, `criticalTruncated=0`, `diagnosticsInconclusive=false` |
| Swapchain Capture (`1280x720`) | `SampledNonBlackPixels=4224`, SHA-256 `A1C701B1DB0987C664628716FA79FE9AFD59301D8A38F7B1C1458828DD6CCC86` | `SampledNonBlackPixels=4224`, SHA-256 `C3FCF7959902AFE41AA668796B437E31F1B7A993BB755C34D325C24DDEC47B6C` |

### B. Android Vulkan on Selected MuMu (`127.0.0.1:7555`, `t096-mumu-sb-v4` & `t096-mumu-cv-v2`)

Device metadata recorded in both reports: `Kind=MuMu`, `Model=ASUS_AI2201_A`, `Api=35`, `Abis=x86_64,arm64-v8a,x86`, `Kernel=aarch64`, `NativeBridge=libnb.so`, `Serial=127.0.0.1:7555`, `AdbServerPort=5037`, `DirtyFingerprint=C537B9D7F176C53D6F95134BDC779AF6D687BD6137A838A63051F3142BE9EBB5`, `SourceFrozen=true`.

| Metric / Witness | `Sandbox` (`t096-mumu-sb-v4`) | `ContentValidation` (`t096-mumu-cv-v2`) |
| --- | --- | --- |
| Status / PID | `Passed`, `ProcessId=13343` | `Passed`, `ProcessId=13634` |
| APK SHA-256 | `EBCF900769C1202CB246DD0E444C6DBD0E7D1BE6D276F2842DC5831A71E8F94E` | `6C6918C97407047B986C6743855FA370A1EE5AFD5C6922B90DB8DAE53A1D81AF` |
| Manifest SHA-256 | `42E892037F25165CD9615E628373E44279E7F6DD0735D126E7A0BB4E91200428` | `B081ADDCFAA94FF6F8034364545E7F543DC317871EA290B5CA94D0ECD4E0FD69` |
| Model Counts / Cycles | `12` instances, `4` nodes/model, `100` settled cycles | `12` instances, `4` nodes/model, `100` settled cycles |
| Baseline -> End (`Play`) | `BaselineComponents=35`, `EndComponents=35`, `BaselineTuples=6`, `OwnerHookReplays=0`, `UnusedSlotResidency=0` | `BaselineComponents=35`, `EndComponents=35`, `BaselineTuples=6`, `OwnerHookReplays=0`, `UnusedSlotResidency=0` |
| Plan / Metadata Watermark | `planCurrent=9264`, `planPeak=103040`, `frameworkMetadata=3138496`, `nativeBytes=0` at `Closed` | `planCurrent=9264`, `planPeak=103072`, `frameworkMetadata=3138496`, `nativeBytes=0` at `Closed` |
| Rendering / GPU Drain | `SurfaceGenerations=["2","1"]`, `DrainTargetSubmitted=1456`, end `submitted=1426 / completed=1425`, `gpuPeak=13632000`, `cpuUploadPeak=5246976` | `SurfaceGenerations=["2","1"]`, `DrainTargetSubmitted=1546`, end `submitted=1549 / completed=1548`, `gpuPeak=13632000`, `cpuUploadPeak=5246976` |
| Swapchain Capture (`1920x1080`) | `SampledNonBlackPixels=4096`, SHA-256 `527C09DD9C980B8E070D79F70275F1628651A58BEE1A883DF742A99AB5EB62BF` | `SampledNonBlackPixels=4096`, SHA-256 `AA827110B98E56FE30D1A4E01E6D5936F496B46918DE28DC09BAFC720E957984` |

## 3. Final Post-Doc Hash-Matched Production Re-Verification (`T104`)

After Phase 9 documentation reconciliation finalized [resource-budgets.md](../../../Docs/Validation/resource-budgets.md) (SHA-256 `CDAE24DFC42EE5D440D10B6000A0275F5C35D2861F806939167E6882C33D4938`), all four Debug production cases were re-built and re-executed sequentially at `DirtyFingerprint = 0BE50D507D26BA4FB40BE5C7333A1200D10B44BE8683782906AA0D6FE5ACE275` (`SourceFrozen = true`):

| Case / Directory | Platform / Project | Status | ProfileHash | Cycles / Surv | DrainSub -> Final Sub / Comp | Artifact / PNG SHA-256 |
| --- | --- | --- | --- | --- | --- | --- |
| `Saved/Validation/015/closure/t104-win-prod/Sandbox` | Windows D3D12 / `Sandbox` | `Passed` | `CDAE24DF...C33D4938` | `100`, `35 -> 35`, `Surf=2,1`, `crit=140/0/0` (`inc=False`) | `1439` -> `1789 / 1788` | Exe `7EED78F8...`; PNG `A1C701B1...DD6CCC86` (identical to `t095-win-prod-v4`) |
| `Saved/Validation/015/closure/t104-win-prod/ContentValidation` | Windows D3D12 / `ContentValidation` | `Passed` | `CDAE24DF...C33D4938` | `100`, `35 -> 35`, `Surf=2,1`, `crit=140/0/0` (`inc=False`) | `1449` -> `1789 / 1788` | Exe `CD1090D8...`; PNG `C3FCF795...DDEC47B6C` (identical to `t095-win-prod-v4`) |
| `Saved/Validation/015/closure/t104-mumu-sb` | Android Vulkan MuMu (`PID 17322`) / `Sandbox` | `Passed` | `CDAE24DF...C33D4938` | `100`, `35 -> 35`, `Surf=2,1` | `1427` -> `1429 / 1428` | Apk `17BBCB59...`; PNG `527C09DD...AB5EB62BF` (identical to `t096-mumu-sb-v4`) |
| `Saved/Validation/015/closure/t104-mumu-cv` | Android Vulkan MuMu (`PID 17592`) / `ContentValidation` | `Passed` | `CDAE24DF...C33D4938` | `100`, `35 -> 35`, `Surf=2,1` | `1531` -> `1549 / 1548` | Apk `E8DFE7E8...`; PNG `AA827110...957984` (identical to `t096-mumu-cv-v2`) |

## 4. Direct Visual Inspection (`T097`)

Completed via direct inspection of all four swapchain PNG captures (byte-for-byte identical between `t095`/`t096` and `t104` re-runs); findings recorded separately from programmatic readiness in [visual-observations.md](visual-observations.md).
