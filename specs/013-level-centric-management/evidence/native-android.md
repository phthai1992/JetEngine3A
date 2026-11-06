# Final Android native matrix

All 12 project/profile/configuration selections pass on one frozen native source snapshot.

- BuildFingerprint: `CFCE4E96AEF5D407FB71E1AE7F92862336D4FE35AD66440D447D7EC435C85146`.
- Resource profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
- Both project selections and Legacy/PlayObjects/LevelStreaming are explicit.
- Public-header contracts, actual compiler includes and old World-root/Level-v1 compatibility are included.

| Project | Profile | Configuration | Passed cases |
|---|---|---|---:|
| ContentValidation | Legacy | Debug | 727/727 |
| ContentValidation | Legacy | Release | 727/727 |
| ContentValidation | LevelStreaming | Debug | 727/727 |
| ContentValidation | LevelStreaming | Release | 727/727 |
| ContentValidation | PlayObjects | Debug | 727/727 |
| ContentValidation | PlayObjects | Release | 727/727 |
| Sandbox | Legacy | Debug | 727/727 |
| Sandbox | Legacy | Release | 727/727 |
| Sandbox | LevelStreaming | Debug | 727/727 |
| Sandbox | LevelStreaming | Release | 727/727 |
| Sandbox | PlayObjects | Debug | 727/727 |
| Sandbox | PlayObjects | Release | 727/727 |

Platform fixtures: 18/18 checks passed.
The exact selected reports/logs are listed in `Saved/V013/p9/selected-android.json`.
[Final reconciliation](traceability.md) verifies their original report, binary/APK,
include/input/build and archived-artifact bindings after quickstart; old or
superseded selections are not counted.

Execution target: selected MuMu `127.0.0.1:16768`, ADB server 5061; native arm64 binaries through its reported native bridge. Actual APK inspections are included in every selection. Physical hardware/OS TERM/INIT is outside this target scope.
