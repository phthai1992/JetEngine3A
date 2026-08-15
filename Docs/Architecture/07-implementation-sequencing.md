# Implementation Sequencing

## Status

- Maturity: required rules
- Scope: how implementation work is divided and ordered
- Last reviewed: 2026-08-15

This document holds sequencing **rules** only. It is deliberately not a plan.

It replaces `07-core-engine-roadmap.md`, removed on 2026-08-15. That document
tried to be a third authority alongside accepted ADRs and per-feature specs, and
drifted out of sync with both: by the time it was removed, three of its items
were unimplementable as written — one required vocabulary inside the Engine
`World` module that `Tests/Architecture/verify-world-vocabulary.ps1` rejects
mechanically, one depended on a module that has no source, and its baseline
table disagreed with its own item notes about the Android arm64 status.

The rules below survived the removal because they are general and because an
accepted ADR depends on one of them.

## Where sequencing lives now

| Question | Authoritative source |
|---|---|
| Why is a boundary the way it is? | `Decisions/` — accepted ADRs |
| What is being built right now, and in what order? | `specs/<NNN>-<feature>/tasks.md` |
| What did a finished feature actually deliver, and what did it defer? | `specs/<NNN>-<feature>/closure.md` |
| Which module may own or depend on what? | `02-module-map.md`, `03-dependency-rules.md` |

A feature that needs a plan opens a spec. A decision that crosses a module
boundary opens an ADR. Neither is recorded here.

## Sequencing rules

- One numbered item is one independently reviewable task.
- Every task must leave Windows buildable.
- Any public contract or foundation change must also pass Android native
  compilation before its sequence is considered complete.
- **Add no generic system until at least two implemented consumers require it.**
  ADR-0008's rationale for rejecting a general component system rests on this
  rule; relaxing it requires a superseding ADR, not an edit to this file.
- Prefer a headless unit test before adding a graphics or device validation.
- Do not combine World storage, scene extraction, and GPU backend changes in one
  task.
- Stop and update the relevant ADR when implementation pressure changes a module
  boundary. An exception to a documented boundary is an architecture change, not
  a review waiver.

## Foundation policy

Reuse The Forge's existing capabilities instead of rebuilding equivalent
systems. The exact approved surface — the Core math gateway, its eight aliases,
and the private adapter boundaries — is defined by Constitution principle II,
[ADR-0006](Decisions/0006-public-forge-math-gateway.md), and
[03-dependency-rules.md](03-dependency-rules.md). It is not restated here, so it
cannot drift.
