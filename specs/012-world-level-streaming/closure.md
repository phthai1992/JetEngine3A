# Feature 012 closure

- Date: 2026-11-05.
- **Status: complete in the owner-approved Windows/MuMu verification scope.**
- All tasks **T001-T113 are complete**.
- Authority: accepted ADR-0025 and Constitution 4.0.0, without a new dependency,
  Foundation role, identity layout, allocator allowance or resource-profile revision.

## Delivered

Both independent projects author INI-selected saved Worlds and separate Levels,
cook/package their full closure, and use explicit production codecs. One World
supports persistent Common, additive RoomA/RoomB, data-only preload, selective
unload, queued visibility and explicit whole-World travel. Required startup and
later candidates publish atomically; errors, cancellation, stale views and unsafe
cleanup preserve their documented ownership/rollback rules. Shared resources use
scoped demands, lower-owned claims/pins and real fence retirement, with bounded
historical tuple reuse and explicit trim. Legacy/PlayObjects remain independent.

Phase 8 also strengthens native/parser/Private/Level-handle boundary fixtures,
ordinary authoring compile contracts and suite ownership. Module/project/runtime
documentation and executable quickstart commands match the implemented behavior.
Prepared/outcome checkpoints and bounded memory samples support actual measurements;
the Windows production harness now retains process handles for reliable exit codes.

## Final selected-platform evidence

- **30 native selections, 19,626/19,626 case executions:** Windows Debug/Release/
  Automation and Android arm64 Debug/Release, both projects and all three profiles.
- Public headers and actual compiler includes pass throughout; all 12 Android APK
  selections pass inspection. Fixtures pass **15/15 Windows, 16/16 Android**.
- Four real production cases each pass **120 cycles / 81 combinations**, two held
  packets, actual incomplete GPU fences/multi-frame uploads, stable Common and the
  exact final trim set. Both platforms observe requalified surfaces 1 and 2.
- Eight supplementary captures pass reset/surface during preparation and graceful
  final shutdown for both projects on Windows and the selected MuMu.
- Timings and current/peak resource observations are recorded with exact-counter
  versus sampled-maximum semantics. No cap is raised; no hitch/FPS/thermal or
  whole-process allocation-peak guarantee is made.
- Source BuildFingerprint:
  `E2614AC3DECEE231DEB26A5F61A975ABF2925DBC24FB7391F3B8BF0FCC54AA5B`.
- Unchanged resource-profile SHA-256:
  `7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`.
- [Audit](../../Saved/Validation/012p8-final2/audit.json): 5,490 archived bindings /
  506 unique files plus compiler/fixture/production/lifecycle evidence checks.

Details: [Windows](evidence/native-windows.md), [Android](evidence/native-android.md),
[quickstart execution](evidence/quickstart.md), [timings/memory](evidence/performance-memory.md),
[all requirements/scenarios/oracles](evidence/traceability.md).

## Owner-approved verification scope and remaining limitations

On 2026-11-05 the repository owner / task requester explicitly clarified:
`không cần trên thiết bị vật lý, tôi nói trên mumu emulator là được`.
The accepted Android verification target is therefore **MuMu**, not physical
hardware. The earlier physical/OS-window closure blocker was stricter than this
requested scope and is removed; the clarification is recorded in the
[validation contract](contracts/validation-contract.md#accepted-verification-scope-2026-11-05).

MuMu serial 127.0.0.1:16768, ADB5061, API35 executes the arm64 code via the reported
libnb.so native bridge. Actual Foundation RenderTargetChange unload/load,
requalified display generations, preserved logical identities/callbacks and
preparation-time reset/surface/shutdown are verified for both projects. This
satisfies V20/US5-S4 and the affected FR/SC rows in the accepted scope.

Physical-device execution and OS native-window TERM/INIT remain **unobserved and
outside this delivery's acceptance scope**, not Passed. Raw reports and their
Open observation fields are preserved; no test was invented or rerun to change
them. T113 closes using the already verified Windows/MuMu receipts, unchanged
native BuildFingerprint and resource profile. No physical GPU/FPS/thermal or
allocation-exact total-process-heap guarantee is added.

Automatic spatial streaming, nested/transformed Level instances, cross-Level
attachment, editor/partitioning, reflection/GC, save games and incremental
construction remain deliberately out of scope, not missing implementation tasks.
Checklist markers and accepted ADR history were not changed. No pre/post implement
extension hooks were registered. No commit, branch switch or destructive cleanup
was performed.
