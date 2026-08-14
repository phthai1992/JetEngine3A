# Closure: World Entity and Transform Storage

**Feature**: 005-world-entity-transform
**Closed**: 2026-08-12
**Branch**: `005-world-entity-transform`
**Commits**: `55f00f9`, `27f68ec`, `cc5da86`, `c41dc43`

All 36 tasks in [tasks.md](./tasks.md) are implemented. Per-step evidence is in
[quickstart-run.md](./quickstart-run.md). This feature is closed with **two
verification obligations deliberately deferred**, recorded below so they are
handed over rather than lost.

## What shipped

| User story | Delivered |
|---|---|
| US1 — safe entity identities | `EntityId` with a world tag, phase-gated creation, destruction applied only at the `DeferredRelease` safe point, permanent rejection of stale and foreign identities. The synthetic `ReleaseToken` seam is gone. |
| US2 — placement | One implicit transform record per entity, identity defaults, TRS round-trip, `ToWorldMatrix` against the pinned convention, copies only across the public contract. |
| US3 — hierarchy | Guarded parenting with ancestor-walk cycle rejection, memoized dirty-subtree world-transform propagation, detach-on-parent-release. |
| US4 — surface survival | Headless proof in `JetEngineRuntimeTests`, plus a real-GPU Windows regression: marker entity byte-identical across 923 samples spanning 20 surface generations. |
| Parity | `JetEngineWorldTests` builds for arm64 in both configurations and runs the same 33 cases as Windows. |

Gates green at closure: Windows Debug + Release + Automation (every test
executable), Android arm64 Debug + Release, and all four architecture scripts
including the new `verify-world-vocabulary.ps1`.

## Deferred — requires ARM64 hardware

Both were skipped because the only connected target was a **MuMu emulator**,
which reports `ro.product.cpu.abi = x86_64` and supplies `arm64-v8a` through a
binary-translation layer. The arm64/NEON binary genuinely executes there, which
is stronger evidence than never running it, but it is not ARM silicon.

### 1. Close SC-002 — cross-platform math parity

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-world-tests.ps1 -DeviceSerial <serial> -Configuration Debug
```

Expect `Status: Passed`, `TestsPassed: 33`, `TestsTotal: 33`, and — this is the
part that closes SC-002 — **`NativeArm64Silicon: True`**. On real hardware the
closing line reads "passed on arm64-v8a" instead of the translation warning.

A failure here means SSE and NEON disagree about TRS composition order or
hierarchy propagation, which is precisely the defect this suite exists to
catch. The named cases the script requires are the convention and hierarchy
ones; a mismatch will name which.

### 2. Close the device leg of SC-003 — entity survival across a real surface loss

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-surface-resume.ps1 -DeviceSerial <serial>
```

Needs the Sandbox APK installed and running on the device first. The emulator
cannot substitute: the script keys off the `the-forge-app` / `term window`
callback marker that a genuine Android surface teardown produces.

Expect `Status: Passed` plus the new marker fields — `MarkerEntity`,
`MarkerSamples`, `MarkerSamplesBeforeReload`, `MarkerSamplesAfterReload`. A
result of `Inconclusive` with "entity survival was not measured" means the
surface recreation itself passed but no marker bracketed it; that is a
measurement gap, not a regression.

The script's logic is already validated without hardware:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/android-surface-resume.ps1 -RunSelfTests
```

covering 1 positive and 7 negative marker cases — changed placement, reissued
generation, `alive=0`, mismatched world tag, incomplete payload, wrong schema,
and markers that fail to bracket the reload.

## Open decisions, not defects

1. **No diagnostic is recorded when `CreateEntity` is rejected.** The rejection
   returns the invalid identity exactly as the contract specifies, and FR-008's
   observable behaviour is tested. Research R8 also wanted a `DiagnosticRecorder`
   entry, which was not wired: `World` has no route to a recorder, and giving it
   one would change the `World` / `WorldContext` / `EngineRuntime` construction
   signatures. Deliberately left for a decision rather than done quietly.

2. **Roadmap 003.17 is blocked.** It places an active-camera record inside
   `World`, which ADR-0007 and ADR-0008 forbid and `verify-world-vocabulary.ps1`
   now rejects mechanically. A superseding or clarifying ADR must decide the
   owner — `World`, `RenderCore`, or Framework — before Sequence 3 reaches it.

3. **Constitution IV judgement call.** This feature made additive changes to
   `IGameInstance`'s public contract, `Core::RuntimeDiagnostic`, and the
   automation trace format. No dependency was reversed and no responsibility
   moved, so it was treated as within an existing contract rather than a
   cross-module architecture change. Approved by the requester on 2026-08-12
   without a separate ADR; recorded here because a later reviewer may reasonably
   want to revisit it.

## Known issues found but not fixed

- `Tests/Architecture/verify-foundation-boundary.ps1 -RunFixtureTests` reports
  success while leaking a non-zero `$LASTEXITCODE` from its invalid-fixture
  child processes, so a caller that checks the exit code sees a false failure.
  Pre-existing; the new `verify-world-vocabulary.ps1` avoids it with an explicit
  `exit 0`.
- `Core::DiagnosticRecorder` never clears. A 20-cycle reload run accumulated
  225,837 events. Pre-existing, debug/automation only (compiled out in Release),
  and tracked separately.

## Next

Sequence 3 (RenderScene boundary, roadmap 003.15 onward) is unblocked. The
`ToWorldMatrix` helper is public so `SceneFramework` can reuse it without a new
home, and the entity storage layout stays private behind the handle contract,
so migrating to split arrays or an ECS later is a private refactor.
