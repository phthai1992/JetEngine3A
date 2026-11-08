# Component production observations

Scope: T098, actual Debug applications on Windows and the explicitly selected
MuMu, 2026-11-08. Each attempt uses an immutable directory, selected build/cooked
artifact/profile binding and original hashed logs. Synthetic fixtures and native
headless scenarios are separate evidence. The [platform matrix](platform-matrix.md)
records complete applicable native/fixture inventories and the assessor-only
post-matrix correction. No report is relabeled with a later source fingerprint.

| Platform / project | Cycles | Final components | Held / retiring | Close target / observed completed | Outcome |
| --- | ---: | ---: | --- | --- | --- |
| Windows / Sandbox | 100 | 4 | 0 / 0 | 792 / 792 | Passed |
| Windows / ContentValidation | 100 | 4 | 0 / 0 | 4850 / 4850 | Passed |
| Android / Sandbox | 100 | 4 | 0 / 0 | 500 / 500 | Passed |
| Android / ContentValidation | 100 | 4 | 0 / 0 | 2447 / 2447 | Passed |

Both real capabilities run through public component APIs on two project-owned
owner classes: Sandbox health damage/removal and ContentValidation timed self-removal.
Every ordered Pending/Ready/Ending/Expired cycle and once-only hook checkpoint
is assessed. Original component/owner identities remain qualified; old refs do
not rebind. Actual store census returns to the live rig after each cycle.

Each application submits four mesh parts, explicitly adds/selects/removes a
second camera, submits the defined empty view and restores the first selection.
Stream unload expires its population, then the runner requests a real host
RenderTargetChange reload and verifies requalified surface generations without
restarting gameplay. OS-native TERM/INIT is not claimed.

Close captures one fixed native submission watermark after the probe owners
expire. Newer empty frames may still submit; completed must reach that recorded
watermark while managed work, held packets and retiring resources drain. The
final census retains the authored main population (four components including
root), not zero global resources. Certified native shutdown follows. No
steady-state WaitIdle or frame-count inference replaces fence completion.

Both runs require actual incomplete-fence/discard and partial-upload/resident
native witnesses. Critical loss, missing context/diagnostic parts, transport loss
or an incomplete interval cannot become Passed. Windows checks its complete
Core export plus host session lifecycle; Android uses the original PID-scoped
observer stream. Source/artifact/profile bindings are rechecked after execution.

## Visual scope

The unmodified runners retain `VisualStatus=Pending inspection`; native submitted
four-item and empty-view records are their programmatic observations. Separate
MuMu captures were reviewed from explicitly discovered SurfaceFlinger display
IDs. Sandbox shows four overlapping colored triangles; ContentValidation shows
the blue assembled mesh region. They are selected-app pixels, not launcher
screenshots or inferred physical-device output. The brief empty-view interval
is certified by native submitted records; screenshots are not misassigned to
that entire interval. No manual Windows pixel inspection is claimed.

| Selected-app capture | SHA-256 |
| --- | --- |
| `android-production-sandbox-a3/screen-rig-4619826948029188612.png` | `826E371D6FF727E8924564F05291EB3FB4307C29FF4A661A9F0B1FCFA75F88A0` |
| `android-production-validation-a1/screen-rig-4619827144452474627.png` | `19A6BE07A04B09F18FFBC3687E4903FEE8CD6A8481CFF4EE85E294ADA415384B` |

Initial default-display captures selected the MuMu launcher and are retained
as non-acceptance observations. The device screencap transport also prepended
a multi-display warning; original bytes/hash and lossless PNG-payload extraction
are recorded in the Sandbox a2 image-transport manifest. They are not gameplay
visual acceptance. Subsequent captures select explicit discovered display IDs.

## Original receipt provenance

Paths below are relative to ignored `Saved/Validation/014/completion`.

| Original report | SHA-256 |
| --- | --- |
| `windows-production-a3/report.json` | `8CCC8BBD061D4DD0C243B6F4BD9BC1AE120C860C98E8112DBE3EF6BBE4C2A970` |
| `android-production-sandbox-a3/report.json` | `1B7B47086558FF84DA39E572C42B063688EA48104331C257922B5763F3A39AE2` |
| `android-production-validation-a1/report.json` | `13B63BA2DCAAB365B64172CB92A96A258F0BB96E66709BBADB2C294296AFBAAC` |

## Retained failures and limits

The original tooling smoke remains Failed at owners_closing. The first
completion Windows run reached done and native shutdown but its assessor
wrongly queried host stage names in the Core event namespace; its Failed
reports are preserved, with a separate assessor reassessment. The first Android
production attempt failed before install because it compared cooker output
instead of the authored published staging inventory. Subsequent controls reject
wrong/missing catalog, runtime-manifest drift, APK extra/corrupt/duplicate bytes
and wrong ABI. None of these original attempts is overwritten.

The selected target is MuMu `127.0.0.1:16768`, ADB server `5038`,
ASUS_AI2201_A/API35, reported `x86_64,arm64-v8a,x86`, kernel `aarch64`, bridge
`libnb.so`. Runners restore modified process environment/device properties.
Release disables native host probe selection and retains separate native matrix
coverage. Windows/MuMu does not establish physical ARM64, OS window TERM/INIT,
FPS, thermal/battery, TSan or whole-process allocation peaks.
