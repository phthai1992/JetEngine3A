# Feature 014 platform matrix

Scope: T097, Windows and selected MuMu, 2026-11-08. These are complete
applicable native/fixture inventories, with public compile contracts and
compiler include extraction. Production observations are recorded separately
in [production](production.md). Only the selected emulator is device evidence.

Base revision: `e1c30698879200bed814df75906e3dab733e69a6`.
Native input fingerprint: `8E945D26C241631DCFBD8F25C61BDAE829B0AD09DA44FC24933BFF7EB43B023B`.
Resource-profile SHA-256: `0F4AEBAEEA270FAB3F056087D9FDC21F9907EE9FA1F63143846542D4038DD8EB`.

Both projects retain Legacy, PlayObjects and LevelStreaming. Windows executes
Debug/Release/Automation; Android executes Debug/Release. Windows-host-only
suites remain explicitly excluded on Android by the inventory; no undeclared
omission is treated as Passed. Synthetic fixtures do not become device runs.

MuMu: serial `127.0.0.1:16768`, ADB server `5038`, ASUS_AI2201_A/API 35,
reported ABI `x86_64,arm64-v8a,x86`, kernel `aarch64`, bridge `libnb.so`.
The user authorized discovery of the opened emulator. No physical ARM64,
OS TERM/INIT, FPS, thermal/battery or total-process peak claim follows.

| Selection | Status | Applicable native cases | Report SHA-256 |
| --- | --- | ---: | --- |
| Windows-Legacy-Debug-Sandbox | Passed | 954 | `B2147A89524DE2062C987710970C20B1496DE0A5B211FED3684BB07D963F88FA` |
| Windows-Legacy-Debug-ContentValidation | Passed | 954 | `F1C24A56FE8D4E9254CE2E505D9812060DDEEE10266758B58C2C660E1273B665` |
| Windows-Legacy-Release-Sandbox | Passed | 932 | `85EF861EEC0153FD58D1928B803D4E60105EA909D07DA6CE4D443B0DF12AE1FF` |
| Windows-Legacy-Release-ContentValidation | Passed | 932 | `97EAD4E3E84C545814A459F69143B98207716520D45C314C3383BD3F44AFB700` |
| Windows-Legacy-Automation-Sandbox | Passed | 954 | `DD6AF3D215D41402D7059AA8641D9037070124136EA4BC6E86B9C0D7F0E72C89` |
| Windows-Legacy-Automation-ContentValidation | Passed | 954 | `2515446CEDB0B848DF62C6678F4408129CAD7F6D111CA484622288C3FCCC5813` |
| Windows-PlayObjects-Debug-Sandbox | Passed | 954 | `A8ACB1B25CB8343BBB9653A56C59EC3FBA8D40516F9D248D60E3D0C715777209` |
| Windows-PlayObjects-Debug-ContentValidation | Passed | 954 | `A374DC64B85DCF43D33B922544E36387062EC886A31740B40CBB15820179A28C` |
| Windows-PlayObjects-Release-Sandbox | Passed | 932 | `100E34D8239888B5009D8B64D147C8406AD0175C57E9239A7172FC0B8203B3D3` |
| Windows-PlayObjects-Release-ContentValidation | Passed | 932 | `0789371BD29DE18C8851A96F419D135E7142FB79BBF9664DA4FD54C6198E5DDA` |
| Windows-PlayObjects-Automation-Sandbox | Passed | 954 | `7F5BB0EB6D5DA14157622408409BFB72055062413ADF61F3D4F1A713283237AE` |
| Windows-PlayObjects-Automation-ContentValidation | Passed | 954 | `FC2499AEDFF43EEB299BF8672E1D9EF8838BE3813A7BA0027986E5526E218C1B` |
| Windows-LevelStreaming-Debug-Sandbox | Passed | 954 | `6DD44507DDB33434A1FB6487D1DBF763ADB5D67AFCBAD8E8647B78DA1A630277` |
| Windows-LevelStreaming-Debug-ContentValidation | Passed | 954 | `1F5A47D9308D59C2975EE697DFD95B2F03CFCCB8F0FF5B40BD39E277610B3E34` |
| Windows-LevelStreaming-Release-Sandbox | Passed | 932 | `6E8074DFCC6736D8C07E27299C6BB7560B8FB30AE51525D3E257EA9C0C5A6DF3` |
| Windows-LevelStreaming-Release-ContentValidation | Passed | 932 | `6BE7CD21F782EAD27CE9306EBEB11B9548E4CCD52D905553E6E209511CA1C58B` |
| Windows-LevelStreaming-Automation-Sandbox | Passed | 954 | `405BE8E2C19B9A4CFAF342808F8F285ACB52F82EC163174C138ED5A3EE982E2E` |
| Windows-LevelStreaming-Automation-ContentValidation | Passed | 954 | `72D722F095B415BF0C324E25321EFA20C54EABA43D2B4EEB377ED77DE0FF3EAC` |
| Windows-Fixtures | Passed | Host fixture selection | `7D7DE3E1AFDC3A45DC003F61B49130E89253691BD12FE5AB4541A69FD6BF0E62` |
| Android-Legacy-Debug-Sandbox | Passed | 874 | `1EC48A7E0D031F164D393E12DCE53A323130BA99A7682B38D71EA220644CCB06` |
| Android-Legacy-Debug-ContentValidation | Passed | 874 | `AA5062800687245BC4D08A42155F6874F014F4F29CCB5DA1F76EB5D266F76288` |
| Android-Legacy-Release-Sandbox | Passed | 874 | `3491A49ECC0990F9B4AAE419B708FA1F9CDB84BDA82430DD28A6928396DA872D` |
| Android-Legacy-Release-ContentValidation | Passed | 874 | `B445D62B8062AB5DAC2E689FFBDFD77EA0E18D0A6129E04D5A488EEBCC8778B2` |
| Android-PlayObjects-Debug-Sandbox | Passed | 874 | `0FAF4C48E30FD50358CA083ECF12CE58E4BAF1ACF53F603A49D2BE021F276503` |
| Android-PlayObjects-Debug-ContentValidation | Passed | 874 | `236502CEF800BD459A24D35C2F821C7CF21AC74E140903D4477979B4A4888CBB` |
| Android-PlayObjects-Release-Sandbox | Passed | 874 | `E0D120C6367E2BEF64F93C9E23C232102BE5E4A8701F01D6E29A4DB0E8D24321` |
| Android-PlayObjects-Release-ContentValidation | Passed | 874 | `0AC0C3A1538FFAFE10C237490AC7B0F884EE3132DCB1E85788D6BE47C63F61FA` |
| Android-LevelStreaming-Debug-Sandbox | Passed | 874 | `4C2678AC3DD5C2C9524D94AF985F2C87AE05F16BDB7035B68755B2CC167799BE` |
| Android-LevelStreaming-Debug-ContentValidation | Passed | 874 | `15E3DC24894B2A0E2D61BCB34F17944F4F8843A41050AA5F1EC9F33586CAAD78` |
| Android-LevelStreaming-Release-Sandbox | Passed | 874 | `3DABF24D367297B564D7518A5052F939FF410A12EB822257DE6CECF87694C837` |
| Android-LevelStreaming-Release-ContentValidation | Passed | 874 | `04D1DEA74BD4C937F2FA04FB41D87AC70714A527E403DC71BABF6AD66C6B0CCB` |
| Android-Fixtures | Passed | Host fixture selection | `3670DBE7DB4F75E573C155237B517BD38D419B6C2D5C9A5F4FA076E14CF8A378` |

The matrix runner archives each successful report and its observed artifacts
before another selection can relink shared outputs. Counts include only
inventory-declared applicable cases; compile-only probes are reported
separately in each report. A cached suite still identifies its original
hashed execution log; no result is reassigned to a later source revision.

| Immutable matrix summary | SHA-256 |
| --- | --- |
| `Saved/Validation/014/completion/final-matrix-a1/runs/332ebbd0/summary.json` | `7F05316B1C04747D5DEECF5C50FF4134B029022E76781C19251525230EF3330F` |

## Retained earlier attempts

`probe-regression-red` retains the two deliberately failing headless
controls with a one-submission GPU lag: 100 cycles complete, but the old
probe never leaves owners_closing. The corrected controls finish while
newer submissions remain outstanding and assert at least 30 empty-view
frames. No steady-state WaitIdle was added to production.

`windows-matrix-a1` retains two Passed Legacy Debug cells and its Failed
Legacy Release attempt after the resource-profile description changed.
The source-change rejection is preserved. The final matrix uses a fresh
directory and the updated profile hash. `windows-matrix-a2` then passed all
18 native cells, while its full fixture selection found reserved gameplay
wording in technical-module READMEs. Those descriptions now use technical
presentation/view vocabulary, without weakening the checker. Normative L3/component table
hashes are unchanged; the profile checker now verifies both separately.

The original T093–T096 real Windows smoke remains Failed in
[production tooling](production-tooling.md); no report is overwritten.


## Post-matrix package-assessor correction

After the full 32-cell run, Android production rejected the correct APK before
installation: the old assessor compared cooker outputs (including index.txt)
instead of the published payload/runtime-manifest/project-catalog inventory.
The correction changes only ComponentEvidence.ps1 and its Android runner. A
709-input hash comparison confirms compiled sources, authored content, build
rules and resource-profile bytes are unchanged. The original matrix remains
bound to its original tooling fingerprint; it is not relabeled as the later
script revision.

The two-platform component and existing PlayObject/LevelStreaming evidence
controls pass again in package-fix-fixtures. Fresh LevelStreaming Debug build
receipts/native executions and real production attempts provide the new runner
bindings. These supplements verify the changed assessment/packaging path; they
do not claim a second complete matrix. Original failed attempts remain intact.

- `Saved/Validation/014/completion/package-assessor-source-delta.json` SHA-256 `4056F1F19B45DD729FC74B308D45C0B34B2CAA39CFF449B3134C75A5C7BB5486`.
- `Saved/Validation/014/completion/package-fix-fixtures/Windows-Debug/report.json` SHA-256 `B445D794CD1E26F92842751DA558A021475A54B26C853C774B1831A1AFFBCE46`.
- `Saved/Validation/014/completion/package-fix-fixtures/Android-Debug/report.json` SHA-256 `F79838035B05F72E30B407BDE17B7D517C60B33B559C907761EBA0AC72936971`.
