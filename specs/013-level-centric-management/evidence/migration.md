# US6: source-preserving migration

T077-T092 are implemented and verified. Production callers, native/profile/package
regressions and actual resource workloads are recorded in
[US6 resource/package evidence](us6-resources-packaging.md). Full P2/final acceptance
remains later work.

The host tool now supports schema-1 explicit mappings and structural dry-run,
receipt-qualified apply, resume and rollback. Plans bind project/input/preimage/
prospective-output hashes and fresh entry identities. A separate host script cooks
isolated prospective packages and runs each project's actual registry checker;
WorldLevelTool has no project compile dependency. Apply rechecks checker, codecs,
staged artifacts and source inventory before publishing any authored byte.

The journal records ownership and each in-flight write before publication, stores
hashed preimage backups and uses atomic per-file namespace replacement. Resume
accepts only recorded complete/partial temporary bytes; rollback touches only
owned outputs matching planned bytes. Changed source, backup, checker, package or
foreign temporary bytes stop with a named conflict. Committed transactions cannot
be silently rolled back; no project directory is deleted or broadly restored.

Test-first receipts under `Saved/V013/p7/`: `t077-red.log` passed 16/19 with three
new migration behavior failures before implementation; `t078-red.log` recorded the
missing CLI contract and is not a runtime oracle. Guarded protocol/temporary/move
host tests pass 22/22 (`migration-temp.log`). Native held-packet/surface/cancel/reset
tests pass 145/145 (`t079.log`); lower-owned fixtures do not claim real GPU evidence.
`migration-final/report.json` records both isolated real-codec pipelines, including
rejected opaque custom data with no passing receipt or authored writes.
`cooker-before-apply/report.json` records deterministic zero-kind-4 closure, two
shader recipes, manual roots and independent wire/failed-publication checks.

The reviewed source mappings are authored in each project's
`Config/LevelMigration.json`. On 2026-11-06, both original projects were applied
through their matching plan/receipt and journal, with every original Content file
hash checked unchanged after commit. Source Worlds/Common/RoomA/RoomB/Resources
and their sidecars remain intact. New entries have independent identities:

| Project | Entry | AssetId |
|---|---|---|
| Sandbox | DefaultEntry | b349dc0c-503f-4476-a7e6-40c6f91f100a |
| Sandbox | AlternateEntry | 0b839850-8d84-43fd-8b42-c08474602512 |
| Sandbox | ResourcesEntry | 0c681b2f-8591-47ca-81e5-8c42cbf34a7b |
| ContentValidation | DefaultEntry | 5541d100-fb00-4d34-bd8f-138f6f9fb60f |
| ContentValidation | AlternateEntry | 85d7f6ca-ed15-4dd7-930d-c034675d8e7b |
| ContentValidation | ResourcesEntry | 225f7462-a21e-4248-9685-24f82be13b48 |

Default/Alternate copy the shared persistent population while keeping different
initial rooms. Their local UUIDs remain Level-scoped. Former unloaded room paths
are explicit AdditionalLevelRoots; schema 3 and `[Levels]` select DefaultEntry.
Legacy/eager factory and technical CookSource metadata is preserved.

`Saved/V013/p7/migration-index.json` binds all actual plan/validation/journal hashes
and mappings; per-project raw material is in `actual-Sandbox/` and
`actual-ContentValidation/`. These pre-apply observations are not substituted for
the later post-migration Windows applications, Android APKs or physical retirement
observations. The full P2/final same-source acceptance remains later work.
