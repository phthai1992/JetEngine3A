# Documentation cleanup and Spec Kit upgrade plan

| Field | Value |
| --- | --- |
| Status | Completed (2026-11-07) |
| Prepared | 2026-11-06 |
| Repository | JetEngine |
| Baseline commit | `7b10b01` — `feat(013): complete level-centric management and verification` |
| Scope | Documentation, agent navigation, Spec Kit installation, and build/validation references affected by documentation relocation |
| Execution method | Follow this document directly; do not generate a Spec Kit feature, plan, or task set for this maintenance work |
| Governing policy | [Constitution 4.0.0](../../.specify/memory/constitution.md), [agent instructions](../../AGENTS.md), and accepted [architecture decisions](../Architecture/Decisions/README.md) |
| Owner | JetEngine repository maintainer |

This work establishes a concise set of current documents, removes superseded implementation checkpoints from that set, and upgrades Spec Kit through a fresh installation in a temporary directory. Current engineering contracts remain discoverable without reconstructing feature history. Historical specifications, accepted decisions, verification limits, and approval evidence remain available for audit.

The executing agent must complete the work in dependency order, verify each exit condition, and report unresolved limits accurately. This plan covers maintenance within the stated scope. It does not authorize a new runtime architecture, changes to platform acceptance criteria, publication, or creation of GitHub issues.

## 1. Required results

The completed change must provide:

1. A clear starting point in `Docs/README.md`, with current implementation status and routes to architecture, module contracts, build instructions, validation, and historical feature records.
2. Architecture and module documents written as coherent current descriptions. Their bodies must not depend on a sequence of appended implementation updates.
3. A complete ADR index covering 0001–0026, with accurate status and partial-supersession relationships.
4. Stable documentation for contracts and operating procedures currently found only in completed feature directories.
5. A historical feature index accounting for every old task, closure limitation, and deferred verification obligation without reopening completed implementation automatically.
6. A default search policy excluding historical feature bodies while retaining explicit history searches.
7. The latest verified stable Spec Kit CLI and project scaffold, installed from a pinned upstream release and generated in staging before application.
8. Preserved project policy and agent configuration, with genuine Spec Kit customization represented through an official supported mechanism.
9. Reproducible checks for links, protected records, managed-file integrity, profile fingerprints, and affected generators.
10. A final report describing completed changes, checks, remaining limitations, and recovery instructions.

This is a context and correctness cleanup. Reducing the number of tracked files is not the primary success criterion; reducing the material read by default is.

## 2. Verified baseline

Refresh these observations at execution time. Record differences rather than forcing the repository back to this snapshot.

| Observation | Baseline |
| --- | --- |
| Tracked project Markdown, excluding The Forge and `Framework/ThirdParty` | 318 files, approximately 3.41 MB before adding this plan |
| Feature Markdown under `specs/` | 178 files, approximately 2.32 MB |
| Combined feature `plan.md` and `tasks.md` | Approximately 0.79 MB |
| ADR files | 26, all Accepted; several partially superseded |
| Installed project scaffold | Spec Kit `0.16.4` |
| CLI on `PATH` | `specify-cli 1.0.12`, installed through `uv tool` |
| Installed integrations | `claude` and `codex`; default `claude` |
| Script type and feature numbering | PowerShell and sequential |
| Local feature pointer | `.specify/feature.json` points to `specs/013-level-centric-management` |
| Current manifest ownership | 12 shared files and 10 skills for each integration |
| Raw managed-file hash differences | 18; every difference disappears when CRLF is normalized to LF |
| Confirmed content changes to manifest-owned files | None in the normalized comparison |
| Unmanaged local agent configuration | `.claude/settings.local.json`; preserve without publishing its contents |
| Latest stable upstream release checked on 2026-11-06 | `v1.3.1`, published 2026-11-05 |
| Release commit | `51f03cfccfe20e6744aefbb76c50521fdf306673` |

The upstream target is supported by the official [v1.3.1 release](https://github.com/github/spec-kit/releases/tag/v1.3.1). At execution, query the latest stable release again. If it changed, pin the new stable tag and commit, inspect relevant changes, and regenerate staging references with that version. Do not use unpinned `main`, a prerelease, or an old reference installation for the final comparison.

The raw hash differences are an end-of-line issue, not evidence that project-specific forks must be carried forward. The `speckit-converge` skill is manifest-owned upstream functionality; do not reclassify it as a JetEngine custom command.

## 3. Scope and invariants

### 3.1 Constitution compliance

| Principle | Maintenance obligation |
| --- | --- |
| I — Dependency direction | Preserve `Project -> Framework -> Engine` and approved lower-layer contracts. Introduce no runtime dependency. |
| II — The Forge containment | Preserve private integration boundaries and the exact Core math gateway. Do not edit the foundation submodule or broaden native access. |
| III — Foundational Core | Add no documentation manager, resource policy, gameplay service, or maintenance capability to Core. |
| IV — ADR before architecture changes | Preserve accepted decisions. Separate a newly discovered architecture change into its own ADR process; continue independent cleanup. |
| V — Ownership and lifetime | Preserve ownership, threading, cancellation, shutdown, and invalidation guarantees while reorganizing their explanation. |
| VI — Proportional verification | Run documentation/governance checks, staging tests, profile/evidence controls, and affected generation checks. Do not manufacture device evidence. |
| VII — Generated output | Keep downloads, staging installations, receipts, and generated views outside authored source or under ignored generated directories. |

### 3.2 Protected material

Preserve these inputs and record their initial hashes:

- `.specify/memory/constitution.md`, approval evidence, and `.specify/memory/proposals/**`.
- Historical decision meaning, decision numbers, approval records, and partial-supersession scope.
- Accepted bodies of ADR-0002, ADR-0004, and ADR-0005, whose hashes are checked by `verify-forge-math-governance.ps1`.
- Historical feature task IDs, checked/unchecked states, requirements, acceptance results, and evidence files.
- Failed, deferred, inconclusive, and unsupported results. None may be relabeled Passed by cleanup.
- Engine/Framework/Project C++ behavior, public headers, source content, asset identities, cooked-format semantics, and resource limit values.
- Existing agent permissions, authentication configuration, unrelated skills, local settings, and installed integration choices.
- Third-party source, licenses, and notices.

Editorial corrections to broken links are permitted when they preserve the historical statement. Record them individually. Do not edit the three hash-protected ADR bodies or update their expected hashes to make cleanup pass.

### 3.3 Spec Kit boundaries

Do not hand-edit upstream-owned scripts, templates, bundled workflows, generated skills, or installation manifests. Generate replacements using the pinned official CLI in staging.

Do not modify `common.ps1` or `create-new-feature.ps1` to accommodate archival. Do not copy old managed files over a fresh installation. Do not change only JSON version fields and call the project upgraded.

Project-authored architecture templates under `Docs/Architecture/Templates/` are different from core templates under `.specify/templates/`. The former may be improved; the latter remain upstream-owned.

Do not invoke `speckit-plan`, `speckit-tasks`, `speckit-implement`, `speckit-converge`, or a Spec Kit workflow to perform this maintenance. Terminal CLI commands used to inspect, install, and verify Spec Kit are upgrade operations, not the planning method.

## 4. Target documentation structure

Retain paths that already express a clear responsibility. Add a document only when it becomes the single maintained home for information without a suitable current home.

~~~text
README.md
AGENTS.md
CLAUDE.md
Docs/
  README.md
  Architecture/
    README.md
    01-architecture-overview.md
    02-module-map.md
    03-dependency-rules.md
    04-runtime-lifecycle.md
    05-game-project-layout.md
    06-architecture-references.md
    07-implementation-sequencing.md
    08-core-lifecycle-design.md       Historical design at original path
    09-runtime-layers.md
    Contracts/
      README.md
      object-runtime.md
      input.md
      rendering.md
      assets-and-resources.md
      cooked-content.md
      gameplay-lifecycle.md
      level-management.md
      errors-and-numerics.md
    Decisions/                       All accepted ADRs remain here
    Guides/
    Reviews/                         Dated historical reviews remain here
    Templates/
  Build/
    Android.md
    Windows.md
  Guides/
    level-authoring-and-migration.md
    spec-kit-maintenance.md
  Validation/
    README.md
    resource-budgets.md
  Plans/
    documentation-cleanup-and-speckit-upgrade.md
specs/
  README.md                          Status and historical follow-ups
  001-engine-entry-lifecycle/         Historical records at original paths
  ...
  013-level-centric-management/
Engine/**/README.md                  Maintained module contracts
Framework/**/README.md
Projects/**/README.md
Scripts/
  Maintenance/
    Update-SpecKit.ps1               Repository-owned staging/apply orchestration
Tests/
  Documentation/
    verify-documentation.py
  Maintenance/
    test-speckit-update.ps1
~~~

The contract names define topic boundaries. If current source review shows a topic is fully covered by a module README, use that README and omit the redundant new contract. Record that disposition; do not create empty files to match the tree.

### 4.1 Historical storage decision

Keep feature directories at `specs/001-*` through `specs/013-*`. Classify them in `specs/README.md` and exclude their bodies from ordinary search after reconciling their disposition.

This replaces the earlier suggestion to move all features elsewhere. It preserves upstream sequential numbering, historical links, and feature paths without customizing Spec Kit. It avoids replacing a historical corpus with hundreds of redirect files.

Do not physically move or delete historical feature directories in this change. A later storage-reduction task may do so after selecting an official supported mechanism and accounting for numbering/references. That is not required to achieve this plan's context-reduction goals.

### 4.2 Authority and reading routes

Keep the authority defined by the constitution. Explain the distinct roles of accepted ADRs, runtime placement, module ownership, dependency rules, module contracts, and implementation history. Do not create a competing authority hierarchy in a status page.

The normal task route is:

1. `AGENTS.md` and relevant governing constraints.
2. `Docs/README.md` to select the topic.
3. `09-runtime-layers.md` before placing a new responsibility.
4. The owning module README and relevant current contracts.
5. Relevant accepted ADRs selected through the decision index.
6. Historical features when the task requires past intent or evidence.

Do not require every coding task to read all architecture documents, all ADRs, or completed feature plans.

## 5. Editorial standard

Write maintained documentation as a complete current edition. Build an outline from its purpose, then rewrite the body against current source and accepted decisions. Delete superseded paragraphs from maintained documents instead of adding another paragraph that overrides them.

Use English for maintained repository documentation, matching the architecture corpus. Use descriptive titles, consistent terminology, short paragraphs, and tables for comparable records. Code examples must match current public source and materially help the reader.

Each maintained document states its scope and review date. Architecture documents also identify the owner and related ADRs. Describe implementation status by capability or module, not by the order features shipped.

Apply these rules:

- Explain current behavior, ownership, and validity conditions.
- Distinguish implemented behavior, compatible legacy behavior, accepted future work, and optional planned boundaries.
- Keep one maintained explanation per rule. Other documents give brief context and a link, unless a binding validator requires specific text.
- Remove `FeatureNNN Phase ...`, task-number headings, approval-chat quotations, and intermediate checkpoint narratives from maintained architecture/module bodies.
- Keep approval evidence in the constitution/ADR records that establish authority.
- Bind measurements/platform claims to their actual verification scope. Windows/MuMu acceptance does not establish physical ARM64, thermal, battery, TSan, or OS-native window-event observations.
- Keep unimplemented boundaries such as PhysicsCore, AudioCore, Platform, CharacterFramework, and ScriptingFramework visibly planned.
- Preserve vocabulary restrictions in engine module READMEs.
- Replace obsolete examples rather than following them with correction notes.
- Preserve substantive `## Module ownership`, `## Module contract`, `## Module errors`, and `## Module compatibility` sections required by module lint.

Aim for roughly 60 lines per root agent entry point, 120 for `Docs/README.md`, and 200 for `09-runtime-layers.md`. These are review targets, not reasons to delete necessary invariants. Explain an exception when needed.

Do not add another roadmap. `07-implementation-sequencing.md` remains sequencing rules, including the two-implemented-consumer gate. Feature task sets remain their own execution records.

## 6. Execution records

Create one ignored execution directory such as `Saved/DocumentationCleanup/<run-id>/`. Use the same run ID throughout.

| Record | Required content |
| --- | --- |
| `baseline.json` | Commit, branch, initial status, tool versions, integrations, protected hashes |
| `markdown-inventory.json` | Every tracked Markdown path, role, size, topic/owner, disposition, inbound references |
| `managed-file-audit.json` | Old ownership, raw/LF-normalized hashes, missing/unmanaged files |
| `customization-ledger.json` | Genuine customization, purpose, source, supported destination, verification |
| `document-dispositions.json` | Keep/rewrite/historical/promote/editorial-fix disposition for every first-party Markdown |
| `contract-migration.json` | Old sections, governing ADRs, maintained homes, historical exclusions |
| `feature-reconciliation.json` | Every open task/closure obligation, disposition, supporting evidence, limits |
| `profile-migration.json` | Old/new paths/hashes, unchanged values, consumers, fingerprint checks |
| `validation-results.json` | Commands, exit codes, scopes, reports, skipped checks with reasons |
| `completion.md` | Concise results and remaining limitations |

Do not commit generated records. Keep a durable summary and repeatable procedures in maintained docs. Never dump local permission settings or secrets into records.


### 6.1 Phase dependencies

| Phase | Prerequisites | Main deliverable | Gate before continuing |
| --- | --- | --- | --- |
| A | Repository instructions and this plan | Inventory, protected hashes, baseline checks | Complete ownership/reference audit |
| B | A | Fresh pinned reference/candidate | Standard generation and customization comparison |
| C | B | Tested updater, applied scaffold, matching persistent CLI | Managed bytes, protected inputs, recovery fixtures |
| D | A and verified current source | Maintained contracts/guides/profile | Complete migration map and correct profile binding |
| E | D | Rewritten architecture/module/entry documentation | Current claims and unchanged accepted policy |
| F | D and E | Historical index, search policy, local-context cleanup | All obligations accounted for and historical retrieval preserved |
| G | C through F | Final validation and report | Definition of done |

Execute C before the broad documentation rewrite so the standard tool installation is established first. D can be researched while B is staging, but source changes, generated-output checks, and evidence snapshots must not overlap.



## 7. Phase A — Inventory and baseline

### A1. Establish the execution workspace

**Inputs:** this plan, current Git state, and repository instructions.

1. Read the constitution, architecture writing guide, runtime layers, and relevant ADRs before changing documentation policy.
2. Record `git status --short --branch` and `git rev-parse HEAD`.
3. Preserve user changes. For unrelated work, use an isolated worktree or a precise change boundary; do not reset or overwrite it.
4. Record persistent CLI location/version, `uv tool list`, integration state, extension/preset state, and scaffold metadata.
5. Capture protected hashes and the local feature pointer. Record the existence/hash of local agent settings without printing their contents.
6. Create the ignored execution directory and unique external temporary staging directory.

**Exit condition:** the baseline/protected-input list is complete; source and managed tooling are unchanged.

### A2. Build the complete inventory

Use `git ls-files` for the tracked-file inventory. Do not rely on a search command that will later honor the new ignore rules.

Classify every first-party Markdown file as:

- maintained entry point;
- maintained architecture or module contract;
- operating guide;
- accepted decision or constitution record;
- historical specification/design/review/evidence;
- upstream-managed tooling;
- project-authored template;
- scaffold placeholder;
- validation fixture.

Record third-party Markdown as excluded upstream material. Do not remove licenses or third-party documentation.

Find references in Markdown, inline code paths, PowerShell/Python, manifests, C++ comments, and evidence-fingerprint rules. A Markdown link scan alone is insufficient.

**Exit condition:** every file has a disposition, every promotion has identified consumers, and no file is deleted because it merely looks generated or repetitive.

### A3. Record baseline checks

Run existing governance/documentation checks that do not need device execution. Preserve pre-existing failures separately from new regressions.

Inspect exact local parameters before running each script. This repository has `verify-module-dependencies.ps1`; do not substitute a guessed `verify-dependencies.ps1`.

**Exit condition:** later checks can distinguish a cleanup regression from a baseline issue.

## 8. Phase B — Stage the standard Spec Kit release

### B1. Resolve and pin the release

1. Read the latest stable release from `https://api.github.com/repos/github/spec-kit/releases/latest`.
2. Reject draft/prerelease results.
3. Record tag, release URL, publication time, and immutable commit.
4. Inspect upgrade notes and the pinned release's help/source for integration, extension, preset, and init behavior.
5. Use one pinned source for all staging invocations, for example `git+https://github.com/github/spec-kit.git@v1.3.1`.

At v1.3.1, initialization uses CLI-bundled assets. The scaffold matches the CLI version; do not assemble it from individually selected repository files or release-template ZIPs. See the pinned [init implementation](https://github.com/github/spec-kit/blob/v1.3.1/src/specify_cli/command_init.py).

**Exit condition:** the target/source are reproducible and match the release checked for this run.

### B2. Audit customizations and line endings

Compare every owned file using actual bytes and an LF-normalized diagnostic hash. Normalization explains differences; it must not be used to disguise content edits or rewrite manifest hashes.

The initial audit found no managed content fork. Confirm that result. Classify `AGENTS.md`, `CLAUDE.md`, and `.specify/memory/**` as project-authored inputs, not core-template patches.

Follow the official [customization guide](https://github.com/github/spec-kit/blob/v1.3.1/docs/how-to/customization.md):

| Actual requirement | Supported destination |
| --- | --- |
| Project constitution/constraints | Existing constitution and project documentation |
| One-project template adjustment | `.specify/templates/overrides/` |
| Reusable adaptation of existing commands/templates | A CLI-installed preset |
| New command/capability | A CLI-installed extension |
| Multi-step automation | A workflow; a workflow overlay when adapting an installed workflow |
| Agent delivery behavior | Integration options, not hand-edited generated skills |

If no customization exists, install no project preset/override. Do not invent one solely to recreate an old layout.

For a real preset, use the official schema and a small compositional contribution instead of copying the entire core command. Install in staging, resolve effective artifacts, and verify generated output for both integrations. See [preset development](https://github.com/github/spec-kit/blob/v1.3.1/docs/presets/developing.md).

**Exit condition:** each customization has one supported home; EOL-only differences are not misclassified.

### B3. Generate an untouched reference installation

Use separate temporary directories:

~~~text
<temporary-parent>/
  reference/       Fresh standard setup with selected integrations/options
  candidate/       Fresh setup plus preserved project-authored inputs
  receipts/        Versions, hashes, ownership sets, comparisons
  backup/          Exact bytes needed to recover only this update
~~~

Use the pinned CLI through `uv tool run --from ... specify` while staging. This does not upgrade the persistent CLI on `PATH`.

A reference sequence for v1.3.1 is:

~~~powershell
$specKitSource = 'git+https://github.com/github/spec-kit.git@v1.3.1'
$specKitStageParent = Join-Path ([IO.Path]::GetTempPath()) ('JetEngine-SpecKitUpgrade-' + [guid]::NewGuid().ToString('N'))
$specKitReference = Join-Path $specKitStageParent 'reference'

uv tool run --from $specKitSource specify init $specKitReference --integration claude --script ps --non-interactive --ignore-agent-tools --integration-options='--events false'

Push-Location $specKitReference
try {
    uv tool run --from $specKitSource specify integration install codex --script ps --integration-options='--skills --events false'
    uv tool run --from $specKitSource specify integration status
} finally {
    Pop-Location
}
~~~

Check pinned CLI help before using the example with a later release. Check every external exit code; PowerShell 5.1 does not convert every native failure into an exception.

Keep both integrations and the existing default. Disable newly introduced Spec Kit native event handlers through the supported integration option; the baseline has no event automation to preserve. Do not change Claude core invocation policy with `--no-model-invocation` in this pass.

Do not install Git or agent-context extensions automatically. They are unnecessary for cleanup, and agent-context generation must not append another large block to root instructions.

The official [integration reference](https://github.com/github/spec-kit/blob/v1.3.1/docs/integrations/cli.md) defines multi-install/default behavior. The [Claude integration](https://github.com/github/spec-kit/blob/v1.3.1/docs/integrations/claude.md) documents the event option and invocation-policy tradeoffs.

**Exit condition:** reference files come solely from the pinned CLI, both integrations exist, and Claude remains default.

### B4. Preserve task-to-issue capability through its official extension

The old installation includes `speckit-taskstoissues`. In v1.3.1 this functionality is supplied by the first-party GitHub extension as `speckit.github.taskstoissues`, not a tenth core command. The pinned [extension manifest](https://github.com/github/spec-kit/blob/v1.3.1/extensions/github/extension.yml) identifies version `1.0.5` and its requirements.

1. Inspect the target CLI's bundled/catalog metadata for `github`.
2. Install the reviewed first-party extension in staging through `specify extension add github`, using an exact catalog version when necessary to select the reviewed release.
3. Confirm installed ID, version, source, and files. Do not silently select a different community package or mutable download.
4. If the catalog lacks that version, use a reviewed local package from the pinned upstream source through official `extension add --dev <path>`. Record the reproducible source; runtime execution must not require a discarded temporary source directory.
5. Use Codex to register its extension commands, then restore Claude as default to register its commands.
6. Verify both generated command names. Application removes only obsolete manifest-owned legacy taskstoissues skills.

Do not run issue creation or perform remote writes. Missing GitHub connector capability is an availability limit, not permission to install account integrations.

**Exit condition:** standard extension namespace, both registrations, no manually maintained legacy alias.

### B5. Generate and verify the candidate

Generate the candidate through the same fresh setup sequence, restore project-authored memory, and install any confirmed custom layers through the official CLI.

Preserve root instructions as project documentation. Never replace the actual constitution with the blank constitution created in an empty reference. Preserve accepted proposals and other project memory.

Compare:

- Actual owned-file bytes against candidate manifest hashes.
- Reference versus candidate files, allowing only output from declared supported custom layers.
- Ownership sets, command names, script type, options, and default.
- Generated paths: no executable path may point accidentally into the temporary reference/candidate root.
- Old-minus-new owned paths, especially legacy taskstoissues skills.
- Unowned files, including unrelated skills and local settings, which remain outside the replacement set.

Treat timestamps and supported local metadata as metadata, not permission to hand-edit CLI state. Never copy old `.specify/integration.json` over fresh state.

**Exit condition:** a complete standard candidate contains preserved project inputs and no core patches.

## 9. Phase C — Apply Spec Kit reproducibly

### C1. Add the repository-owned update orchestrator

Implement `Scripts/Maintenance/Update-SpecKit.ps1` as a thin wrapper around official CLI operations and manifests. Do not reimplement template rendering, numbering, or command registration.

| Concern | Required behavior |
| --- | --- |
| Mode | Explicit `Stage` and `Apply`; default `Stage` |
| Target | Verified stable tag, immutable commit, matching CLI source |
| Stage | Fresh reference/candidate setup in a unique temporary directory |
| Apply input | Completed receipt and destination baseline still matching the audit |
| Owned writes | Candidate-generated files and approved CLI metadata paths only |
| Obsolete paths | Old owned paths absent from the new ownership union; unexplained content edits stop application |
| Project memory | Protected; never replaced with reference defaults |
| Local settings/unrelated skills | Preserved |
| Failure | Restore changed files from this operation's exact backup |
| Repeat execution | Reapplying a verified candidate introduces no unintended change |
| Output | Version/source, ownership changes, checks, rollback location |

Use native PowerShell operations with literal paths. Validate every destructive target against the intended repository/staging root and reject reparse/symlink escapes. Never use broad mirror/delete against `.agents`, `.claude`, `.specify`, or the repository root.

Save/restore process-local `SPECIFY_*` settings. Do not alter user/machine environment variables or repurpose `$HOME`/`$CODEX_HOME`.

Add isolated fixture cases for: unknown-file preservation; modified old owned content; missing candidate files; protected memory; tampered receipts; stale baselines; obsolete-file deletion; path escapes; repeat application; and injected mid-apply rollback. No fixture may mutate the real repository.

**Exit condition:** the tested updater reproduces and applies the candidate without touching protected/unowned inputs.

### C2. Align managed-file line endings

Inspect actual staged output before choosing attributes. Add narrow `.gitattributes` rules after general PowerShell CRLF rules so checkout preserves bytes emitted by the pinned standard setup. Prefer `text eol=lf` where staging emits LF; use the corresponding explicit ending if official generation requires something else. Do not normalize generated files after their manifests have been sealed. Cover:

- `.specify/scripts/**` and `.specify/templates/**`;
- integration manifests and CLI-owned integration/init metadata;
- managed bundled workflow/extension files;
- `.specify/.gitignore`;
- `.agents/skills/speckit-*/**` and `.claude/skills/speckit-*/**`.

Do not renormalize the repository. Do not normalize the constitution, historical evidence, ADR bodies, third-party files, or unrelated native scripts.

Verify raw hashes after application and in a fresh checkout fixture. A normalized-only comparison is insufficient.

**Exit condition:** actual managed bytes match official generation and manifests without weakening validation.

### C3. Apply the candidate and upgrade the persistent CLI

1. Recheck the destination baseline and back up exact affected files/metadata.
2. Apply through the updater, including ownership-aware obsolete-file removal.
3. Verify protected memory/local settings immediately.
4. Upgrade the persistent `uv tool` installation to the same pin:

~~~powershell
uv tool install specify-cli --force --from git+https://github.com/github/spec-kit.git@v1.3.1
specify version
specify integration status
specify self check
~~~

5. Inspect each output. Exit code zero from Windows self-upgrade instructions does not prove replacement.
6. Confirm the persistent CLI, staged scaffold, integration manifests, and documented target agree.

On Windows, upstream self-upgrade for a running `uv tool` installation prints an external install command instead of replacing its own environment. Use the documented external install after the invoking CLI exits. See the pinned [upgrade guide](https://github.com/github/spec-kit/blob/v1.3.1/docs/upgrade.md).

**Exit condition:** CLI and project files use the verified target, with no unexplained missing/modified owned files.

### C4. Write the permanent maintenance procedure

Create `Docs/Guides/spec-kit-maintenance.md` covering:

- CLI versus scaffold version.
- Latest stable discovery followed by exact pinning.
- Stage, inspect, verify, apply, and recover.
- Integration/default/options and GitHub extension command migration.
- Supported customization homes and the actual ledger outcome.
- EOL rules and raw managed-file integrity.
- Preservation of constitution, local settings, specs, and unrelated skills.

Do not copy this full plan or execution log into the guide.

**Exit condition:** future upgrades need no undocumented manual patch procedure.


## 10. Phase D — Extract current contracts

### D1. Establish source and authority for each contract

Use current public headers, implementation behavior, tests, and accepted ADRs to determine what is current. Historical feature documents supply rationale and requirements; they do not override accepted decisions or prove current behavior.

Build a section-level migration ledger for all 34 historical contract files. Classify sections as maintained elsewhere, promoted/rewritten, historical-only, or deferred. Do not copy an old contract wholesale when later ADRs supersede part of it.

| Historical family | Maintained destination and review focus |
| --- | --- |
| 001 entry and 002 Android contracts | `04-runtime-lifecycle.md`, Launcher/ForgeBackend READMEs, `Docs/Build/Android.md`; separate session/surface lifetime |
| 003 math | Core README, constitution and ADR-0006; exact alias surface and numerical conventions |
| 004 lifecycle and 005 entity | Current lifecycle, EngineRuntime/World READMEs; safe points, identity, deferred release |
| 006 rendering and 007 depth | Rendering contract, RenderCore/Renderer/GraphicsRHI; checked view results and reverse-Z |
| 008 object runtime | Object runtime contract/README and ADR-0011/0012/0013; completed L2 versus deferred World:Object stage 3 |
| 009 input | Input contract and Application/Launcher/project READMEs; ADR-0014/0019/0020 rather than retired polling |
| 010 assets, cooked format, errors, numeric validation | Asset/resource, cooked-content, errors/numerics contracts |
| 011 gameplay API/integration | Gameplay lifecycle and GameFramework README; borrow invalidation and unsafe cleanup ownership |
| 012 authoring, cooked content, resources, integration | Cooked-content, resources, gameplay and Level contracts; supported World-root compatibility |
| 013 manager, lifecycle, authoring/migration, validation | Level contract, lifecycle document, authoring/migration and validation guides |

Preserve one simulation World, admission/reuse bounds, invocation-bound manager authority, cancellation acknowledgement, Stop-before-Release, publication safe points, retained unsafe cleanup, and separation of logical close from packet/fence/resource retirement.

**Exit condition:** every still-binding rule has one maintained home and governing source; stale plan sentences are not promoted as current behavior.

### D2. Write current contracts and operating guides

Create only necessary contract files from the topic map. Explain ownership, public data/operations, lifetime, ordering, threading, failure, compatibility, bounds, and verification where applicable.

Do not reproduce every function signature. Link actual public headers/tests. Keep lower-layer contracts free of gameplay meaning they do not own.

Promote repeatable instructions from old quickstarts into:

- `Docs/Build/Windows.md` for current Windows generation/build/run.
- Rewritten `Docs/Build/Android.md` for supported Android workflows.
- `Docs/Guides/level-authoring-and-migration.md` for host-only source operations and guarded migration.
- `Docs/Validation/README.md` for evidence interpretation, checks, and platform limits.

Historical quickstarts/evidence remain at their paths. Active README links point to maintained guides.

**Exit condition:** ordinary work no longer requires a completed feature plan to understand the current workflow.

### D3. Reissue the resource profile at a maintained path

Create `Docs/Validation/resource-budgets.md` as a clean current profile, preserving normative limits and semantics from `specs/010-architecture-remediation/p1-resource-budgets.md`.

Remove obsolete task references from the maintained edition. Keep the original document/hash in history. Rewritten prose has a new hash: record both hashes and the editorial-reissue reason. Do not claim byte/hash equality after changing prose.

Declare `/Docs/Validation/resource-budgets.md text eol=lf` in `.gitattributes` and create the maintained edition with LF endings. Its fingerprint is a byte contract; prove those bytes survive a fresh checkout. Leave historical profile bytes unchanged.

Prove unchanged values:

| Limit | PC | Android |
| --- | ---: | ---: |
| Outstanding host IO requests | 128 | 64 |
| Aggregate reserved IO chunks | 8 MiB | 4 MiB |
| Maximum read chunk | 1 MiB | 1 MiB |
| Maximum cooked payload | 64 MiB | 16 MiB |
| CPU asset allocation pool | 256 MiB | 96 MiB |
| GPU asset allocation pool | 256 MiB | 128 MiB |
| Retiring subset of GPU pool | 64 MiB | 32 MiB |
| New upload bytes per rendered frame | 8 MiB | 4 MiB |
| Demand/metadata cap per session | 1024 | 1024 |

Preserve reservation before admission, overflow checks, shared-request accounting, cancellation acknowledgement, fence-qualified retirement, bounded retry/backpressure, and separation of asset pools from other process/device memory.

Update all live consumers in one contribution:

~~~text
Scripts/Build/GenerateProjectComposition.ps1
Scripts/Build/GenerateLevelStreamingComposition.ps1
Tests/Integration/content-production-android.ps1
Tests/Integration/content-production-windows.ps1
Tests/Integration/gpu-production-android.ps1
Tests/Integration/gpu-production-windows.ps1
Tests/Integration/input-production-android.ps1
Tests/Integration/input-production-windows.ps1
Tests/Integration/level-streaming-production-android.ps1
Tests/Integration/level-streaming-production-windows.ps1
Tests/Integration/p1-resource-profile.ps1
Tests/Validation/ValidationEvidence.ps1
Tests/Validation/assess-p2-live.ps1
Tests/Validation/run-validation.ps1
Tests/Validation/test-evidence.ps1
Tests/Validation/test-p2-live-evidence.ps1
~~~

Search for additional consumers; this list is not permanently exhaustive.

Update the build-record filter in [ValidationEvidence.ps1](../../Tests/Validation/ValidationEvidence.ps1). Its current special inclusion rule covers resource-budget Markdown under `specs/`. The new exact profile path must remain a native build/evidence input even though ordinary Markdown is excluded.

Do not silently fall back to the old profile. Do not rewrite stored hashes or translate an old Passed bundle into a new-source/profile result. Script/profile changes legitimately alter current bindings; historical evidence retains its original inputs.

Add focused checks proving that the new profile enters source identity, changed profiles reject stale receipts, a missing profile fails clearly, generated composition contains the actual new hash, and limit values/semantics remain unchanged.

**Exit condition:** live consumers use the maintained profile; current evidence binds it; old receipts are untouched.

## 11. Phase E — Rewrite maintained documentation

### E1. Rewrite architecture as current descriptions

| File | Required result |
| --- | --- |
| `01-architecture-overview.md` | Product areas, current capabilities, engine/framework boundary; remove repeated feature/remediation checkpoints |
| `02-module-map.md` | One current ownership/dependency table with implemented/header-only/planned status from source/catalog; remove superseded target tables |
| `03-dependency-rules.md` | Allowed edges, public/private boundaries, native containment, data-crossing rules; link detail instead of repeating phase progress |
| `04-runtime-lifecycle.md` | Integrated application/session/World/Level/object/surface/resource lifetimes, safe points, startup, failure, shutdown, recovery |
| `05-game-project-layout.md` | Current source/content/config/generated-output ownership and two independent consumers |
| `06-architecture-references.md` | Reference-only intent and prohibition on importing Unreal machinery |
| `07-implementation-sequencing.md` | Sequencing rules and two-consumer gate; updated routes without a feature roadmap |
| `08-core-lifecycle-design.md` | Historical design at original path; migrate needed unique rules and remove from normal reading order |
| `09-runtime-layers.md` | Compact placement authority: layer table, compile/call distinction, sanctioned L4/L5 relationship, placement procedure, deliberate gaps |
| Architecture README/writing guide | Current topic routing, statuses, maintenance rules; no requirement to read all history |
| Architecture templates | Current document roles/metadata; preserve module lint section names |

Do not simplify away the math exception, FoundationHost byte-source authorization, native input boundaries, or deferred World:Object stage 3.

**Exit condition:** no maintained page needs a later checkpoint paragraph to correct an earlier current claim.

### E2. Correct the ADR index without rewriting decisions

Rebuild the index as one complete table: number, current status, concise subject, and precise supersession links. Include ADR-0021, 0022, and 0023 as Accepted in the main table.

Remove obsolete Proposed listings and duplicate approval-chat narratives from the index. Link actual acceptance records. A partially superseded ADR is not wholly obsolete.

Preserve decision meaning and approval evidence. No renumbering, merging, deletion, or semantic shortening of accepted ADRs.

**Exit condition:** index and actual records agree; all frozen decision-body hashes pass.

### E3. Rewrite module and project READMEs

Review every first-party README inventoried by A2, including short placeholders. Prioritize:

~~~text
Engine/README.md
Engine/Source/README.md
Engine/Source/Programs/README.md
Engine/Source/Runtime/README.md
Engine/Source/Runtime/{Core,Application,ObjectRuntime,World,EngineRuntime,Asset,GraphicsRHI,ForgeBackend,RenderCore,Renderer}/README.md
Engine/Source/Programs/{Launcher,AssetCooker,ProjectTool,ShaderCompiler}/README.md
Engine/Foundation/README.md
Framework/README.md
Framework/Source/README.md
Framework/Source/{GameFramework,SceneFramework,CharacterFramework,ScriptingFramework}/README.md
Framework/Source/Programs/WorldLevelTool/README.md
Projects/{Sandbox,ContentValidation}/README.md
Projects/Sandbox/{Config,Content/Scenes,Content/Models,Source}/README.md
Scripts/README.md
Tests/README.md
Tests/Validation/README.md
~~~

Replace false architecture-only/no-source claims with actual status. Keep genuinely planned programs/modules planned. Remove World's duplicate `Queued Level presentation` section. Replace Asset's obsolete `ADR0021 remains Proposed` statement with a coherent current preparation description.

Keep substantive ownership/contract/error/compatibility sections, source links, and accepted-decision links. Preserve exact math-gateway text currently required by governance; deduplicate surrounding checkpoints instead of weakening the validator.

Consolidate common project operating instructions in shared guides. Each project README retains its own composition, identities, controls, entry points, and different behavior.

Retain useful small placeholders. Correct stale claims in them, but do not prioritize deleting a few bytes over useful navigation.

**Exit condition:** every README is reviewed/classified; implemented capabilities are not absent and planned systems are not shipped.

### E4. Rewrite the entry points

Rewrite root `README.md`, `Docs/README.md`, and architecture README around the final structure. Root status must include current engine/two-consumer capabilities instead of stopping at feature 010.

Keep `AGENTS.md` and `CLAUDE.md` concise and consistent. Preserve rules; route to current docs and explicit history retrieval. Do not embed this plan, feature logs, or full ADR summaries.

Root instructions remain authored documentation. Spec Kit integration files remain CLI-generated.

**Exit condition:** a new agent can identify the current source of truth and owner without loading closed plans.

## 12. Phase F — Reconcile and archive feature history

### F1. Reconcile task and closure status

Create `specs/README.md` with feature path, delivery scope, historical state, closure/evidence, and remaining verification references.

Start from this baseline:

| Feature | Checked | Unchecked | Required treatment |
| --- | ---: | ---: | --- |
| 001 entry | 47 | 0 | Record implemented historical delivery and missing closure; Draft is not the current engine state |
| 002 Android | 56 | 3 | Reconcile physical-device/full-flow obligations |
| 003 math | 46 | 13 | Distinguish superseded docs/checks from unobserved hardware acceptance |
| 004 lifecycle | 75 | 1 | Preserve deliberately-not-done/N/A rationale for T045 |
| 005 entities | 36 | 0 | Carry both deferred closure obligations despite all tasks being checked |
| 006 rendering | 48 | 3 | Carry deferred Android/device legs |
| 007 reverse-Z | 26 | 0 | Carry deferred hardware obligations |
| 008 objects | 67 | 0 | Completed stages 1/2; stage 3 remains a future consumer/decision gate |
| 009 input | 65 | 4 | Separate N/A, partial interactive acceptance, hardware limits, successor changes |
| 010 remediation | 102 | 0 | Preserve exact Windows/MuMu scope and unmeasured physical/TSan limits |
| 011 gameplay | 111 | 0 | Use final closure rather than stale implementation-pending spec |
| 012 streaming | 113 | 0 | Record scope and compatibility partly superseded by 013 |
| 013 Level management | 110 | 0 | Final delivery, bounds, Windows/MuMu scope |

For each of the 24 unchecked tasks and every deferred closure obligation, record:

- completed by an identified successor, with specific evidence;
- explicitly not applicable, with original reason;
- superseded requirement, with governing decision/feature;
- still deferred, with missing observation/environment;
- unresolved, when evidence supports no stronger claim.

Do not change historical checkbox markers to make the index consistent. A 16/16 requirements checklist is not implementation/device acceptance.

The index is a history/follow-up register, not a new execution tracker. New implementation needs appropriately scoped future work.

**Exit condition:** no obligation disappears and checkbox counts alone establish no completion claim.

### F2. Repair known broken references

Handle individually:

1. ADR-0008 references deleted `07-core-engine-roadmap.md`. Correct editorially to appropriate retained history/current sequencing without implying the old sequence exists.
2. The dated review links deleted `ForgeInputSource.h`. Resolve a real historical source reference; otherwise present the old path and exact commit-based retrieval as history. Do not substitute unrelated current code or recreate a dummy header.
3. Feature 006's requirements checklist has the wrong relative path to ADR-0009. Correct only the link; preserve requirement/checkbox markers.

Repeat the complete scan. Three initial findings are a baseline, not a guarantee of completeness.

**Exit condition:** maintained links resolve; historical retrieval limits are specific/bounded, not silently suppressed.

### F3. Exclude historical bodies from ordinary searches

Add repository-owned `.rgignore` entries for each reconciled historical feature by explicit path. Do not ignore all `specs/` or use a glob hiding future feature 014.

Exclude historical `08-core-lifecycle-design.md` and dated review bodies from broad ordinary documentation search. Keep explicit index links and original files.

Do not hide current ADRs, constitution, module READMEs, promoted contracts, or the maintained profile. Architecture/security validators must still inspect their complete required scope; do not make them honor context-search exclusions.

Document explicit history lookup, for example:

~~~powershell
rg --no-ignore -n --glob '*.md' 'ObjectId' specs/008-object-runtime-core
~~~

Use `git ls-files` for full audits. Verify normal search sees current contracts/index and a scratch future feature, while explicit history search retrieves archived bodies.

**Exit condition:** closed plans stop dominating search; standard numbering/history retrieval remains intact.

### F4. Clear stale local feature context

Back up `.specify/feature.json`, then remove its stale completed-feature pointer through documented local-state handling. Do not create a fake cleanup feature.

Leave the pointer absent when there is no active feature. Verify standard missing-context behavior and read-only inspection with an explicitly selected historical feature.

Changing integration default is not feature selection; preserve that distinction.

**Exit condition:** a later agent does not accidentally resume 013 from local state.


## 13. Phase G — Verification

### G1. Add a focused documentation verifier

Implement `Tests/Documentation/verify-documentation.py` using the standard library or an available parser. Inventory tracked docs independently of `.rgignore` and check:

- Maintained local links/source links, including anchors where reliably supported.
- Correct handling of fences, external URLs, fragments, templates, and intentional fixtures.
- ADR index coverage and agreement with actual status/supersession metadata.
- Duplicate headings with repeated identical bodies in maintained pages.
- Stale Accepted/Proposed contradictions in maintained status sections.
- Live code dependencies on the historical resource profile.
- Ordinary maintained contracts whose only specification is an archived feature plan.
- Search exclusions that hide future features or current contracts.
- Protected records/markers against the baseline.

Do not ban every occurrence of `planned`, `pending`, or a feature number. Legitimate future boundaries and failure states must remain expressible.

Any historical missing-artifact exception needs an individual path, reason, scope, and retrieval/owner note. Do not exempt the whole historical corpus from all checks.

**Exit condition:** verification detects cleanup risks without enforcing incidental wording or encouraging duplicate boilerplate.

### G2. Run the required validation matrix

Use Windows PowerShell 5.1, available on the baseline host. PowerShell 7 is not installed there. Process-local `-ExecutionPolicy Bypass` may run repository checks without changing machine policy.

| Check | Required scope | Acceptance |
| --- | --- | --- |
| Documentation verifier | Tracked first-party Markdown and referenced code | No unexplained maintained-link/status/reference failures |
| Updater fixtures | Isolated projects | Ownership, rollback, tampering, stale baseline, containment, idempotence pass |
| Fresh Spec Kit comparison | Both integrations/shared files | Actual bytes/manifests match official generation or declared supported custom layers |
| Governance | `verify-forge-math-governance.ps1` | Approvals, aliases, frozen bodies pass unchanged |
| Foundation boundary | Production entry and fixtures | No native include/public-type containment regression |
| World vocabulary | Actual modules and fixtures | Rewritten module READMEs preserve restrictions |
| Dependencies | Both platforms/projects, three profiles | Catalog/contract direction and fixtures pass |
| Module documentation views | Windows and Android | Required sections and source/Accepted-ADR links resolve |
| Generated output | Repository | Generated files remain ignored/untracked |
| Evidence controls | Existing and P2 synthetic controls | Deferred/inconclusive/old/mismatched results do not become current Passed evidence |
| Profile binding | Maintained profile and isolated mutations | Values unchanged; actual new hash used; missing/changed inputs reject stale binding |
| Composition generation | Two projects, two platforms, three profiles | New profile hash, unchanged factories/root semantics/identities |
| Native regression | Windows Debug and Android compilation affected by generation | Current build/generation works without public/runtime behavior changes |
| Search policy | Normal and explicit history search | Old plans cold; future features visible |

Representative existing commands, run sequentially:

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-forge-math-governance.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-world-vocabulary.ps1 -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Windows -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-module-dependencies.ps1 -Platform Android
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/export-module-views.ps1 -Platform Windows -RunFixtureTests
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/export-module-views.ps1 -Platform Android
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/test-evidence.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/test-p2-live-evidence.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-generated-output.ps1
~~~

Expand dependency checks across `-Project Sandbox|ContentValidation` and `-CompositionProfile Legacy|PlayObjects|LevelStreaming`. Run choices separately; the vertical bar here is not literal PowerShell syntax.

Inspect the current entry-point parameters for generation/native checks. `Tests/Validation/run-validation.ps1` supports Windows `Debug`/`Native` execution. Verify Android compilation through the current generator/build path without claiming device execution.

Do not mutate a device without an explicitly selected authorized target. Full thermal/battery/TSan/physical-device reacceptance is outside this cleanup. Preserve those limits; do not produce a fresh production milestone bundle from maintenance checks.

Run source-identity/generated-output checks on a stable authored tree. Fix failures and rerun affected checks. Do not repeatedly run the expensive entire matrix without a relevant change.

### G3. Verify standard behavior without an agent workflow

Use external scratch projects to prove:

1. Fresh setup produces selected integrations/core commands.
2. Extension namespaces and both integration registrations are correct.
3. No legacy taskstoissues skill survives as a duplicate.
4. Template resolution selects core with no custom layers.
5. Any real declared custom layer resolves into generated output.
6. Preserved 001–013 directories and no later feature propose sequential number 014. If the repository advanced, expect its maximum plus one.
7. Dry-run/path-only inspection does not mutate the feature pointer or historical specs.
8. The live repository has no stale completed-feature pointer after F4.

The v1.3.1 helper supports `create-new-feature.ps1 -DryRun`. Test that helper and inspect the generated specify skill's standard selection instructions; do not assume the skill delegates all numbering to the helper.

Do not run an agent command that writes a real maintenance feature.

### G4. Review writing and context reduction

Read each maintained page independently. Review its outline before polishing sentences. Check status against source, ownership against the catalog, and architectural claims against decisions.

Measure normal authored onboarding bytes/lines before and after, separately from:

- Immutable constitution/ADRs.
- Historical feature bodies excluded from search.
- Upstream skills whose size belongs to the selected release.

Target a 50 percent reduction in repeated checkpoint prose across maintained overview/module/dependency/lifecycle/layer pages. If needed contracts prevent that target, report the actual result and reason rather than deleting guarantees.

Report measured size/search visibility, not invented token savings or a claim that every Markdown file was previously auto-loaded.

**Exit condition:** the corpus is coherent, substantially less repetitive, and sufficient for future implementation.

## 14. Change boundaries and recovery

Use reviewable logical groups:

| Group | Includes | Checkpoint |
| --- | --- | --- |
| Tooling | Updater, narrow EOL rules, fresh scaffold/integrations/extensions, maintenance guide | Fixtures, official-byte comparison, protected memory/settings |
| Contract/profile relocation | Current contracts/profile, consumers/fingerprint rule, focused tests | References, profile/evidence, generation |
| Editorial cleanup | Architecture, module/project/entry READMEs, operating guides, ADR index | Governance, lint, source-reference review |
| History/navigation | Reconciliation, explicit search exclusions, local pointer, final report | Preserved tasks/evidence/approvals; numbering and retrieval |

These are review/commit boundaries, not authorization to push or publish. Do not stage unrelated user files.

Recovery rules:

1. Restore only paths changed by this operation. Never use repository-wide `reset --hard` or cross-shell recursive deletion.
2. Roll back profile consumers and fingerprint rule together; do not leave mixed bindings.
3. Recover the persistent CLI using its captured old source/version. Project metadata alone does not downgrade it.
4. Restore the feature pointer only to its captured value if recovery needs it.
5. Preserve failed receipts/reasons. Do not erase failed evidence to create an apparently clean run.
6. Separate a source/accepted-architecture discrepancy from editorial maintenance; do not silently redefine the rule.

## 15. Definition of done

Complete only when:

- Every first-party Markdown has a recorded disposition.
- Normal reading describes current source without appended historical overrides.
- All 26 ADRs appear accurately; accepted meaning/approval evidence survive.
- The constitution and three hash-protected bodies are unchanged.
- Module READMEs pass ownership/contract/error/compatibility lint.
- Current contracts/repeatable guides have stable maintained homes.
- Resource limits are unchanged, editorial hash migration is explicit, consumers/evidence inclusion are correct.
- No live script requires the historical profile path.
- Every unchecked task/deferred closure obligation is accounted for without falsifying results.
- Historical feature paths remain available and cold by default.
- Future numbering/read-only selection work without core patches.
- Persistent CLI/scaffold match the run's verified latest stable release.
- Managed files derive from fresh setup or declared supported customization, with no unexplained raw drift.
- Unrelated skills, local permissions, project memory, and third-party source remain protected.
- Required checks pass or an actual external limitation is precisely reported without being relabeled success.
- No generated research/staging/test output is tracked.
- No unrelated implementation/content changes are included.

The final report states actual release/commit, changed responsibilities/files, before/after reading-route size, follow-up dispositions, checks/scopes, and limits. Explicitly mention task-to-issue command migration and profile/evidence binding changes.

After execution, mark this plan completed with a short result record. Keep it outside the normal coding-task route; do not turn it into another required architecture page.

## 16. Instructions for the executing agent

Start at A1 and proceed in order. The material choices are made: preserve accepted architecture, generate Spec Kit in external staging, use official customization mechanisms, keep historical feature paths, and write coherent current documentation.

Resolve routine editorial/path/implementation choices from the current repository and pinned upstream. Do not ask the user to reconfirm this same maintenance scope. If a missing fact blocks one step, continue independent authorized work and report the exact unresolved condition.

Do not stop after another plan, a sample rewrite, a template, or an upgrade command. Complete the maintained corpus, staged upgrade, historical reconciliation, and required verification before handing work back.





## 17. Execution result (2026-11-07)

Completed phases A-G. Execution followed this maintenance plan without creating a
Spec Kit feature or using an agent workflow. No commit, push or publication occurred.

| Phase | Result |
| --- | --- |
| A | Baseline `7b10b0142907d74e0bc260d3bbf93aa697a19f46`; initial user plan preserved; full Markdown dispositions, reference/protected-input audit and baseline checks recorded. |
| B | Fresh independent official reference/candidate; 18 old raw differences were EOL only; no content preset/override required. |
| C | Tested ownership-aware updater and exact rollback; final CLI/scaffold **1.3.2**, commit `55264c2f2f2d1146f02abc543cb913dcdf1f9342`. Stable changed from 1.3.1 during execution, so staging/apply were repeated. Claude/Codex retained, Claude default, native events disabled. GitHub **1.0.5** supplies `speckit.github.taskstoissues`; obsolete core aliases removed. All 30 manifest-owned hashes and 49 fresh-checkout paths match actual official bytes. |
| D | Eight maintained topic contracts plus build/authoring/validation guides. All 34 historical contract files mapped by section. Resource profile reissued at `Docs/Validation/resource-budgets.md`; all live consumers and build/evidence inclusion use its actual new hash. |
| E | Complete current editions of architecture, module/project/area READMEs and entry points. All 26 accepted ADRs indexed with partial supersession; constitution, approvals and frozen bodies retained. |
| F | All 24 unchecked tasks and closure limits reconciled without changing markers/results. Feature paths retained, explicit search exclusions, real historical-source retrieval fixes and stale local pointer removal verified; standard dry-run proposes 014. |
| G | Documentation verifier: 336 first-party pages, zero failures. Existing governance/boundary/vocabulary/dependency/module/evidence/generated-output matrix passed (12 dependency selections, both platform views). Updater/profile/standard-behavior and raw checkout controls passed. Final Windows Debug native inventory: 800/800 cases plus public-header/include checks; both Android Debug LevelStreaming projects compiled and APK builds passed. |

Measured context: the same 60 authored onboarding/overview/module pages changed
from **319,287 bytes** to **77,129 bytes**. Including all 14 new topic homes,
the maintained reading group is **123,116 bytes**, a **61.44% reduction**.
The 178 historical feature pages (2,334,589 baseline bytes) remain available and
cold in ordinary search. Constitution/ADRs and upstream skills are measured
separately; no automatic-load or token-saving claim is made. Mandatory governance
gateway text remains repeated where the binding validator requires it.

The historical profile SHA-256 remains
`7CEDC26F16D77C0C6C774D24B87E2483ED7B08BB11F27EC2D150F198574BF54C`;
the LF editorial reissue is
`CDEC6633CD5246AC8A9445E14CF2D3A8019655B4F41FE425D5BF001FB27855E8`.
Normative limits/accounting/cancellation/fence semantics are unchanged. Current
evidence includes the new exact path; missing/changed profiles and old-profile
receipts reject. Historical receipts keep their original hashes/results.

No cleanup implementation remains outstanding. Physical ARM64, OS-native TERM/INIT,
thermal/battery, TSan and broader performance claims remain limited by their
original records. Android maintenance validation compiled packages without device
execution; it creates no new production milestone or physical acceptance.

Ignored execution records, individual editorial fixes and exact original bytes:
`Saved/DocumentationCleanup/20261107/`. Final staging receipt/backups are under
`%TEMP%/JetEngine-SpecKitUpgrade-20261107-v132/`; the earlier
`%TEMP%/JetEngine-SpecKitUpgrade-20261107-verified2/` backup retains pre-upgrade
0.16.4 bytes. Recover successive applies in reverse order and reinstall the CLI
separately; restore only operation-owned paths. The permanent procedure is
[Spec Kit maintenance](../Guides/spec-kit-maintenance.md). Local settings are
unchanged and recorded by hash only.
