# Final lifecycle observations

Frozen BuildFingerprint: `CFCE4E96AEF5D407FB71E1AE7F92862336D4FE35AD66440D447D7EC435C85146`.
Unchanged resource profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.

| Platform | Project | Cycles | Worlds | Tuples | Result |
|---|---|---:|---:|---:|---|
| Windows | Sandbox | 120 | 12 | 81 | Passed |
| Windows | ContentValidation | 120 | 12 | 81 | Passed |
| MuMu | Sandbox | 120 | 12 | 81 | Passed |
| MuMu | ContentValidation | 120 | 12 | 81 | Passed |

Each application observes at least two main/two additive assets, >64 historical visual tuples, two held packets, actual incomplete native fences and multi-frame uploads, and exact final-main definition/visual trim under unchanged caps. Preload/discard and hidden-but-updating presentation are separately assessed against real native render counts.

Raw receipts/logs: `Saved/V013/p9/final-v3/lifecycle-*/`.
[Final reconciliation](traceability.md) now verifies their source/profile,
binary/APK/log and actual lifecycle bindings after quickstart.

Each same-process native reset creates a fresh PlayGame/World/player, rejects the old manager and token within the preserved application arena, records actual render-target reloads during pending preparation and play, and completes checked shutdown in both sessions. These observations do not certify physical hardware or OS TERM/INIT.

Each of the four cases records two preparation reloads, one playing reload,
sessions `[1,2]` and checked shutdowns `[1,2]`. Old World/player `12:12` / `1:1:12`
become fresh `13:1` / `2:1:1`; the old manager returns Cancelled and token NotFound.
Surface reload preserves gameplay identity; session reset replaces it.
