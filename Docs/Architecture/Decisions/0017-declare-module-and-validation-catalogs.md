# 0017: Declare module ownership and validation coverage once

- Status: Accepted
- Date: 2026-10-31
- Decision owners: Repository owner; Windows/Android build, architecture policy and test infrastructure owners
- Scope: Authored module metadata, both build generators, architecture gates and validation reporting
- Supersedes: None; refines enforcement of Constitution I, V, VI and VII
- Superseded by: None

## Acceptance record

- Accepted: 2026-10-31 by the repository owner / task requester for every listed affected-owner scope.
- Evidence: `Tôi chấp nhận ADR 0012–0018 và đề xuất sửa Constitution II.`
- Confirmation: the requester subsequently authorized correction of all seven analysis findings and synchronization of the decisions/Constitution, while explicitly excluding production implementation.
- Implementation status: not implemented by this documentation change. Historical conditional/proposal wording below describes the reviewed design; the Accepted status governs authority. Native builds, capability proofs and device acceptance remain required tasks.

## Context

Review R05/R13/R14 found duplicated platform manifests, incomplete dependency enforcement, stale validation inputs and conflicting module documentation. Passing a foundation-specific scanner does not prove that private includes or every module edge are valid. A single source of truth must be usable by both generators and the test runner without changing runtime ownership.

## Decision drivers

- PC and Android must compile the same common sources and enforce the same public/private boundary.
- New modules and tests must not silently escape validation.
- Existing deterministic generators and Windows independence from Android prerequisites must survive.
- Agents need a small, explicit owner/dependency/test inventory instead of inferring it from include lists.

## Considered options

1. Keep two manifests and extend lists of forbidden module names in each checker.
2. A shared authored module catalog with platform overlays and a matching test inventory.
3. Replace the build system and generators wholesale.

## Decision

Choose option 2, incrementally. Add `Scripts/Build/JetEngineModules.psd1` as the authored catalog. Each module declares a stable name, owning source root, Public/Private roots, public and private dependency names, common sources, supported platforms and finite capabilities such as foundation math. Platform manifests retain toolchains, native source additions, packaging, shader variants and foundation project adaptation. They consume the shared catalog; neither platform generator imports or probes the other's toolchain.

Add `Tests/Validation/JetEngineValidation.psd1` for test targets, owning module, configurations, host/device requirements and applicable checks. A suite may be inapplicable only through an explicit rule with a reason. A required suite without a runnable producer, artifact or report fails coverage; it is never silently skipped.

Architecture checking resolves actual authored include paths, including relative traversal, to module ownership; only declared public edges cross modules. Private headers are available only to their module and explicitly declared owning tests. Unknown module names, unresolved governed include forms and cycles fail closed. Compiler-resolved include evidence is used where supported, with a capability preflight; unsupported extraction is a reported limitation, not a successful semantic scan. Existing symbol checks remain defense in depth.

Vocabulary checking separates source declarations/identifiers from comments. A negation in a trailing comment cannot waive a code violation. This check protects existing ADR vocabulary rules; it does not infer semantic purity from naming alone.

The proposed runner at `Tests/Validation/run-validation.ps1` takes explicit configuration, platform, scope and authorized device serial. It writes schema-versioned evidence under ignored `Saved/Validation/<run-id>/`: source revision and dirty-tree fingerprint, catalog hash, toolchain, expected/observed suites, artifacts, durations and statuses. Statuses are `Passed`, `Failed`, `Deferred`, `Inconclusive`, `NotApplicable`; only the first passes a required gate. Evidence schema 1 is development tooling data, not a runtime save format.

## Ownership and lifetime

Catalogs are repository-owned authored input. Generated projects, dependency extracts and evidence are disposable outputs. Runtime modules gain no dependency on build/test tools. Each report is tied to one source/configuration/artifact set; device evidence from a different APK or revision cannot close the current gate.

## Rationale

Two concrete consumers already exist: Windows generation and Android generation. A shared catalog removes duplicated common declarations without introducing a generic build scheduler or replacing native tools. A declared test inventory also makes omission observable.

## Consequences

### Positive

- Both platforms share common source/dependency coverage.
- Agents can determine owner and required checks mechanically.
- Negative fixtures prove boundaries rather than trusting scanner names.

### Negative

- Catalog validation and platform overlays become supported tooling contracts.
- Compiler dependency extraction needs explicit toolchain capability handling.
- Migration must compare generated graphs, not merely solution text.

### Follow-up work

- [ ] Accept this ADR before introducing the catalog/runner contracts.
- [ ] Freeze current source, dependency and test inventories; port one target through both generators first.
- [ ] Prove equivalence of common source graphs, then migrate remaining targets and remove duplicate common lists.
- [ ] Generate implemented dependency diagrams from the catalog and reconcile module documentation.
- [ ] Document the validation command and reporting schema in `Tests/README.md`.

## Validation

Both native build matrices pass after migration. Fixture tests reject a cross-module private relative include, an undeclared/new module edge, cycles, missing suite registration and a declaration hidden by a negated comment. Android package inspection reaches the APK itself. Windows validation passes with Android prerequisites absent. Android device tests require native ARM64 evidence and APK fingerprint agreement. Deterministic-generation and generated-output gates remain mandatory.

## Migration and removal

Migrate catalog consumers in small changes, keeping Windows buildable. Compare normalized inputs/graphs and suite inventories before removing old declarations. A single provenance-tagged compatibility adapter may read the old manifest during migration; it must not become a second permanent authority. Rollback restores generators and catalogs together through authored inputs, never by editing generated projects. Replacing the catalog format requires schema migration and a new ADR if ownership or public tool contracts change.

## Revisit conditions

Dynamic plugins, multiple build hosts or new target platforms require metadata the catalog cannot express; dependency extraction costs materially harm local iteration; platform overlays begin duplicating common ownership again.

## References

- [Review R05, R13, R14](../Reviews/2026-10-31-aaa-architecture-review.md)
- [Constitution](../../../.specify/memory/constitution.md)
- [Dependency rules](../03-dependency-rules.md)
- [Remediation plan](../../../specs/010-architecture-remediation/plan.md)
