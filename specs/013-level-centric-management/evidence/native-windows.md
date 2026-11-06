# Final Windows native matrix

All 18 project/profile/configuration selections pass on one frozen native source snapshot.

- BuildFingerprint: `CFCE4E96AEF5D407FB71E1AE7F92862336D4FE35AD66440D447D7EC435C85146`.
- Resource profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
- Both project selections and Legacy/PlayObjects/LevelStreaming are explicit.
- Public-header contracts, actual compiler includes and old World-root/Level-v1 compatibility are included.

| Project | Profile | Configuration | Passed cases |
|---|---|---|---:|
| ContentValidation | Legacy | Automation | 800/800 |
| ContentValidation | Legacy | Debug | 800/800 |
| ContentValidation | Legacy | Release | 778/778 |
| ContentValidation | LevelStreaming | Automation | 800/800 |
| ContentValidation | LevelStreaming | Debug | 800/800 |
| ContentValidation | LevelStreaming | Release | 778/778 |
| ContentValidation | PlayObjects | Automation | 800/800 |
| ContentValidation | PlayObjects | Debug | 800/800 |
| ContentValidation | PlayObjects | Release | 778/778 |
| Sandbox | Legacy | Automation | 800/800 |
| Sandbox | Legacy | Debug | 800/800 |
| Sandbox | Legacy | Release | 778/778 |
| Sandbox | LevelStreaming | Automation | 800/800 |
| Sandbox | LevelStreaming | Debug | 800/800 |
| Sandbox | LevelStreaming | Release | 778/778 |
| Sandbox | PlayObjects | Automation | 800/800 |
| Sandbox | PlayObjects | Debug | 800/800 |
| Sandbox | PlayObjects | Release | 778/778 |

Platform fixtures: 18/18 checks passed.
The exact selected reports/logs are listed in `Saved/V013/p9/selected-windows.json`,
including fresh resume directories. [Final reconciliation](traceability.md) verifies
their original report/live-or-archived artifact/include/input/build bindings after
quickstart; old or superseded selections are not counted.
