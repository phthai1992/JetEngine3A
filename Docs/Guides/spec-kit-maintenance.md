# Maintaining Spec Kit

Scope: repository tooling. Owner: repository maintainer. Reviewed: 2026-11-07.

The persistent `specify` CLI and the project scaffold are separate installations.
Both now use stable **1.3.2**, commit
`55264c2f2f2d1146f02abc543cb913dcdf1f9342`, from the
[official release](https://github.com/github/spec-kit/releases/tag/v1.3.2).
Do not treat metadata edits as an upgrade.

## Upgrade procedure

Read the official latest stable release API, resolve its tag to a commit, review
release notes and CLI help, then pass both pins to the repository updater:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Maintenance/Update-SpecKit.ps1 -Mode Stage -Tag v1.3.2 -Commit 55264c2f2f2d1146f02abc543cb913dcdf1f9342
```

The [updater](../../Scripts/Maintenance/Update-SpecKit.ps1) generates independent
reference and candidate installations outside the repository through the official
CLI. Inspect the receipt, ownership changes, extension registrations and raw file
hashes. The candidate preserves project memory. Stage rejects modified managed
content; CRLF-only differences are diagnosed separately. Run
[isolated fixtures](../../Tests/Maintenance/test-speckit-update.ps1) before Apply.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Maintenance/Update-SpecKit.ps1 -Mode Apply -Receipt <absolute-receipt-path>
uv tool install specify-cli --force --from git+https://github.com/github/spec-kit.git@55264c2f2f2d1146f02abc543cb913dcdf1f9342
specify version
specify integration status
specify self check
```

Apply checks the receipt seal, candidate bytes, destination baseline and protected
inputs. It replaces generated owned paths and explicit CLI metadata, removes only
obsolete owned files, and restores exact backups on failure. Reapplication is a
verified no-op. Keep the external staging directory until review is complete.

## Integrations and customization

Claude remains default; Codex skills are also installed. Native events are disabled
through `--events false`; Claude model invocation retains the upstream default.
The first-party GitHub extension is pinned to **1.0.5** and registered with both
integrations. Use `speckit.github.taskstoissues` (delivered as
`speckit-github-taskstoissues`); the obsolete `speckit-taskstoissues` core skills
were removed. Installation does not create issues or authorize remote writes.

The audit found no content forks. `speckit-converge` is standard upstream content.
No project preset or override is installed. Project constraints belong in the
constitution and authored docs. Use official template overrides for a local
template change, presets for reusable adaptations, extensions for new commands,
and workflows/overlays for automation. Never patch managed scripts or skills.

Narrow `.gitattributes` rules retain official bytes: core scripts/templates/skills
use LF; Windows-generated state/registration metadata and GitHub skills use CRLF.
Validate raw hashes against manifests after checkout; normalized hashes diagnose
EOL drift and never replace manifest hashes. Root instructions, specs, local
permissions and unrelated skills remain authored/unowned inputs.

## Local context and recovery

`.specify/feature.json` is ignored local selection state. With no active feature,
back it up outside the authored tree and remove that exact file. Read-only history
inspection can use process-local `SPECIFY_FEATURE_DIRECTORY=specs/013-level-centric-management`
with `SPECIFY_FEATURE_NO_PERSIST=1` and `check-prerequisites.ps1 -PathsOnly`;
restore the old environment afterward. Changing integration default does not
select a feature. Feature directories stay at their original paths for numbering.

To recover an apply, restore only paths in its `backup-*/applied.json` using exact
backup bytes; remove only paths recorded as originally absent in the receipt.
Resolve concurrent edits before restoration. Restore profile consumers and their
fingerprint rule together. The captured old CLI was `specify-cli 1.0.12`; reinstall
that exact official version independently if CLI recovery is required. Restore a
saved local pointer only when resuming its feature. Never use a broad reset/mirror.
