# 0003: Document architecture before implementation

- Status: Accepted
- Date: 2026-08-02
- Decision owners: JetEngine project
- Scope: development workflow
- Supersedes: none
- Superseded by: none

## Context

The initial repository must establish terminology, ownership, and dependency rules before concrete APIs make accidental boundaries expensive to reverse.

## Decision drivers

- Prevent premature implementation from defining architecture implicitly.
- Give contributors a consistent way to propose and review changes.
- Distinguish accepted structure from speculative implementation details.

## Considered options

1. Begin implementation and document the resulting structure later.
2. Create only a directory tree.
3. Create the tree together with authoritative architecture documents, templates, and ADRs.

## Decision

JetEngine begins with structure and documentation only. Runtime code and build configuration will be added in a later, explicitly scoped milestone.

## Consequences

### Positive

- Module ownership and dependency direction can be reviewed independently of code.
- Early changes are inexpensive.
- Future implementation plans can reference stable architectural terms.

### Negative

- The repository is intentionally not buildable during this phase.
- Some details remain proposed until validated by implementation.

### Follow-up work

- [ ] Review architecture documents before selecting the first implementation milestone.
- [ ] Create implementation ADRs when choosing the build system and initial runtime contract.

## Validation

The repository must contain no JetEngine source implementation or build-system configuration at the end of this phase.

## Revisit conditions

This decision is complete when the project explicitly authorizes implementation work.
