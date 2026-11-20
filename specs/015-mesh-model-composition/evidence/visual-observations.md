# Feature 015 Visual Observations (`T097`)

Scope: Direct visual inspection of all four app-bound swapchain PNG captures from `T095` (Windows D3D12) and `T096` (Android Vulkan on MuMu `ASUS_AI2201_A`, API 35, `arm64-v8a` via `libnb.so`).

All four screenshots were captured with both Main (`ModelsEntry`, 4 authored + 2 `CreateModel` = 6 instances, top row) and Stream (`ModelsStream`, 4 authored + 2 `CreateModel` = 6 instances, bottom row) open simultaneously (`12` model instances total) during `HoldVisualCapture` on cycle `0`.

## Artifact Inventory

| Platform | Project | Resolution | Sampled Non-Black | Capture Path | SHA-256 |
| --- | --- | --- | --- | --- | --- |
| Windows (D3D12) | `Sandbox` | `1280x720` | `4224` | `Saved/Validation/015/us6/t095-win-prod-v4/Sandbox/Sandbox-win.png` (and final `t104-win-prod`) | `A1C701B1DB0987C664628716FA79FE9AFD59301D8A38F7B1C1458828DD6CCC86` |
| Windows (D3D12) | `ContentValidation` | `1280x720` | `4224` | `Saved/Validation/015/us6/t095-win-prod-v4/ContentValidation/ContentValidation-win.png` (and final `t104-win-prod`) | `C3FCF7959902AFE41AA668796B437E31F1B7A993BB755C34D325C24DDEC47B6C` |
| Android (Vulkan / MuMu) | `Sandbox` | `1920x1080` | `4096` | `Saved/Validation/015/us6/t096-mumu-sb-v4/Sandbox-android.png` (and final `t104-mumu-sb`) | `527C09DD9C980B8E070D79F70275F1628651A58BEE1A883DF742A99AB5EB62BF` |
| Android (Vulkan / MuMu) | `ContentValidation` | `1920x1080` | `4096` | `Saved/Validation/015/us6/t096-mumu-cv-v2/ContentValidation-android.png` (and final `t104-mumu-cv`) | `AA827110B98E56FE30D1A4E01E6D5936F496B46918DE28DC09BAFC720E957984` |

## Inspection Results

### `Sandbox` (`House` model — `Sandbox-win.png` & `Sandbox-android.png`)

1. **Multi-node layout (`pivot` + `shell` + `porch` + `trim`)**: All 12 `House` instances render in two separated horizontal rows of 6 (`Main` upper row `y = +1.7`, `Stream` lower row `y = -1.9`) on a clear background with zero overlap, clipping, or duplicate overlay artifacts.
2. **Per-slot isolation on `shell` (`wall`, `roof`, `glass`, `unused_nonzero`)**:
   - `MainHouse0`, `MainRt1`, `StreamHouse0`, and `StreamRt1` display crisp un-overridden defaults: red wall/chimney, blue roof, cyan windows, multicolored right-side `porch` triangle, and hidden `trim`.
   - `MainHouse1` renders textured gradient/checker overrides on both `wall` and `roof` while its cyan `glass` windows and `porch` remain isolated at default appearance.
   - `StreamHouse1` overrides only `roof` (textured top) while preserving the red `wall` and cyan `glass` slots.
3. **Node overrides, pivot offsets, and visibility**:
   - `MainHouse2` and `StreamHouse2` enable the upper-left `trim` triangle (`visible = true`); `StreamHouse2` hides the right-side `porch` triangle (`visible = false`).
   - `MainHouse3` shifts the `pivot` parent node upward (`y = +0.9`), moving `shell` and `porch` together cleanly; `StreamHouse3` shifts `pivot` downward (`y = -0.5`) with `wall` overridden.
4. **Runtime `CreateModel` and sibling isolation**:
   - `MainRt0` displays the runtime `CreateModel` `glass` override plus post-spawn `SetMaterialOverride("wall", matRuntimeA)`, upward `pivot` offset (`+0.55`), and toggled `trim` visibility (`true`).
   - Adjacent sibling `MainRt1` (spawned from the same `PreparedModelRef` in `ModelsEntry`) and `StreamRt1` remain completely unaffected (crisp red walls, blue roofs, cyan windows, default `pivot`, hidden `trim`).
5. **Cross-platform parity**: `Sandbox-win.png` (D3D12 `1280x720`) and `Sandbox-android.png` (MuMu Vulkan `1920x1080`) match visually across all 12 instances, material assignments, visibility states, and child transforms.

### `ContentValidation` (`Assembly` model — `ContentValidation-win.png` & `ContentValidation-android.png`)

1. **Distinct geometry & taxonomy (`hub` + `frame` + `module` + `anchor`)**: Renders an independent U-bracket `frame` (amber/orange), inner `panel` (green) with two diagonal magenta `beacon` studs, right-side `module` square, and left-side optional `anchor` square — visually distinct from `Sandbox`'s `House` silhouette.
2. **Per-slot isolation & overrides**:
   - `MainAssembly0`, `MainRt1`, `StreamAssembly0`, and `StreamRt1` show default orange `frame`, green `panel`, magenta `beacon` studs, right `module`, and hidden `anchor`.
   - `MainAssembly1` overrides `frame` and `beacon` while `panel` stays green and `module` remains default; `StreamAssembly1` overrides only `beacon` while leaving both `frame` and `panel` untouched.
   - `MainAssembly2` shows left `anchor` (`visible = true`) and right `module` overrides; `StreamAssembly2` hides `module` (`visible = false`) and reveals `anchor` (`visible = true`).
   - `MainAssembly3` shifts `hub` UP (`+0.85`), moving the assembled children coherently; `StreamAssembly3` shifts `hub` DOWN (`-0.5`) with `panel` overridden.
3. **Runtime `CreateModel` and sibling isolation**:
   - `MainRt0` displays runtime `panel` + `beacon` overrides, upward `hub` offset (`+0.65`), and toggled `anchor` (`visible = true`), while sibling `MainRt1` stays cleanly at baseline colors and offsets.
4. **Cross-platform parity**: `ContentValidation-win.png` (D3D12 `1280x720`) and `ContentValidation-android.png` (MuMu Vulkan `1920x1080`) agree across all 12 `Assembly` instances without material leaks or geometry corruption.
