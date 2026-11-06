# US3: direct Level replacement checkpoint

T053-T064 are implemented and verified. This checkpoint covers replacement and
failure handling; production content migration and the final resource workloads
remain later phases.

Direct opens replace the World and all its populations, including same-main
restarts and opening a previously additive asset as main. The session game and
ObjectTable survive. The existing checked close/preflight driver is reused;
legacy OpenWorld retains its idempotent current-World behavior.

Tests first exposed a real candidate same-main bug: it borrowed the opening
startup token instead of reserving a transaction-owned reopen. The buildable red
suite passed 132/133 (`Saved/V013/p56/native-red.log`). Candidate same-root opens
now reserve a separate token, commit for a later boundary or cancel on rollback.
Superseding a committed pending open also records its cancellation before adoption.
An earlier cleanup-order test incorrectly combined two separate World teardowns;
that assertion was corrected and is not counted as a behavior-red oracle.

Native tests cover A+B+C replacement, coalescing, same-main/additive-as-main,
history after travel, old preparation acknowledgement, preflight preservation,
post-close worldless recovery, unsafe retained close/native retry and candidate
commit/rollback. Leased managed tests inject constructor, Setup, Prepare, Start,
Ready, Stop and Release failures; hooks are not replayed, each World finishes all
Stop passes before Release, and cleanup cannot obtain manager authority. Same-main
manager reuse expires its old invocation authority while retaining the game.
SceneFramework tests exercise provisional root metadata, bounded retained plans,
cancellation restoration and zero constructors during preflight. Both real project
factories/codecs additionally execute isolated direct-root travel/reopen cases.

| Native selection | Passed aggregate cases |
|---|---:|
| Windows Debug | 753/753 |
| Windows Release | 731/731 |
| Windows Automation | 753/753 |
| MuMu Sandbox Debug / Release | 687/687 each |
| MuMu ContentValidation Debug / Release | 687/687 each |

Windows fixtures passed 16/16; Android fixtures passed 17/17. Both compiler/header
and actual include checks passed; all four Android selections inspected their
production APK. Counts aggregate overlapping registered suites, not unique cases
or coverage percentages. Shipping content remains in its explicit legacy mode;
these isolated Level-root observations do not claim the later migration completed.

The immutable report/hash/source/profile index is
`Saved/V013/p5-index.json`, SHA-256 `B7EA5E67BD4D6FD47D77A59A470D2FA4367A25E87F7627774F3F856FD9F0BD14`. Native source
BuildFingerprint: `C79455BC18BF680EB69BB863ADAFF3A2C5509D5B828F226B7124579FE4FB9F1C`.
The resource profile remains
`7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
MuMu serial `127.0.0.1:16768`, ADB server 5061, ASUS_AI2201_A/API35, native bridge
`libnb.so`; emulator execution is not physical-device evidence. Raw attempts and
focused probes remain under `Saved/V013/p56/`; final reports are under `p5-*`.

No before/after implementation extension hooks are registered.

T076 additionally reran these US3 regressions on the final Phase 6 native source;
[US4 evidence](us4-stream-level.md) binds that newer nine-report/source/artifact
reconciliation. This Phase 5 index remains its historical checkpoint.
