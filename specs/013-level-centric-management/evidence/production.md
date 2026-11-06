# Final production observations

Frozen BuildFingerprint: `CFCE4E96AEF5D407FB71E1AE7F92862336D4FE35AD66440D447D7EC435C85146`.
Unchanged resource profile SHA-256: `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.

| Platform | Project | Cycles | Worlds | Tuples | Result |
|---|---|---:|---:|---:|---|
| Windows | Sandbox | 120 | 12 | 81 | Passed |
| Windows | ContentValidation | 120 | 12 | 81 | Passed |
| MuMu | Sandbox | 120 | 12 | 81 | Passed |
| MuMu | ContentValidation | 120 | 12 | 81 | Passed |

Each application observes at least two main/two additive assets, >64 historical visual tuples, two held packets, actual incomplete native fences and multi-frame uploads, and exact final-main definition/visual trim under unchanged caps. Preload/discard and hidden-but-updating presentation are separately assessed against real native render counts.

Raw receipts/logs: `Saved/V013/p9/final-v3/production-*/`.
[Final reconciliation](traceability.md) now verifies their source/profile,
binary/APK/manifest/log and exact observed workload bindings after quickstart.
