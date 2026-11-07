# Writing Architecture Documentation

Scope: architecture writing procedure. Owner: repository maintainer. Reviewed: 2026-11-07.

## Purpose

Architecture documentation should make important boundaries and decisions understandable without requiring readers to reconstruct them from source code. It describes why the system has a shape, who owns each responsibility, and what dependencies are permitted.

It is not a complete API reference, task log, or speculative feature list.

## Choose the correct document type

| Need | Document type |
|---|---|
| Explain the repository or a large subsystem | System architecture document |
| Define one module's ownership and contract | Module architecture document |
| Record a choice and its trade-offs | Architecture Decision Record |
| Explain a repeatable engineering process | Guide |
| Describe a future idea without approval | Proposal, clearly marked `Proposed` |

Use the templates under `Docs/Architecture/Templates` rather than starting with an empty document.

## Required metadata

Every architecture document must state:

- title;
- status or maturity;
- scope;
- owner;
- last-reviewed date;
- related modules and ADRs.

Do not use `Current` or `Latest` as a substitute for a review date.

## Writing process

1. Define the question the document must answer.
2. Identify the owner and affected modules.
3. Write goals and non-goals before proposing structure.
4. Draw the smallest diagram that explains dependency, lifecycle, or data flow.
5. State ownership and forbidden responsibilities explicitly.
6. Describe important interfaces semantically, without inventing premature APIs.
7. Document lifecycle, data ownership, failure behavior, and threading when applicable.
8. Link related ADRs and reference documents.
9. Review the complete edition against current source and accepted decisions.
10. Replace stale paragraphs; keep checkpoint/approval narratives in historical records.

## Architecture versus implementation detail

Architecture documentation should include:

- module boundaries;
- dependency direction;
- responsibility and ownership;
- lifecycle and state transitions;
- cross-thread or cross-process data flow;
- persistent formats and compatibility policy;
- security, performance, and reliability constraints;
- decisions that are expensive to reverse.

Usually exclude:

- private helper class names;
- exact function signatures that are not yet stable;
- temporary task breakdowns;
- line-by-line algorithms;
- generated directory listings;
- details discoverable immediately from a single implementation file.

## Diagrams

Use diagrams only when they make a relationship clearer than prose.

- Use a flowchart for module dependencies or data flow.
- Use a sequence diagram for startup, frame phases, loading, or shutdown.
- Use a state diagram for resource or object lifecycle.
- Use a tree for directory ownership.

Diagram rules:

1. Show direction and label what an arrow means.
2. Keep backend details out of high-level diagrams.
3. Use the same module names as the Module Map.
4. Put explanatory text immediately below the diagram.
5. Update the diagram and prose in the same change.

## Naming and placement

- Repository-wide architecture lives under `Docs/Architecture`.
- A module's concise contract lives in that module's `README.md`.
- Detailed module architecture may live under `Docs/Architecture/Modules/<ModuleName>.md` when needed.
- Decisions use `Docs/Architecture/Decisions/NNNN-short-title.md`.
- Filenames use lowercase kebab-case except conventional `README.md`.

## Review checklist

Before accepting a document, confirm:

- [ ] The problem and scope are clear.
- [ ] Goals and non-goals are stated.
- [ ] Every major responsibility has exactly one owner.
- [ ] Allowed and forbidden dependencies are explicit.
- [ ] Public versus private knowledge is clear.
- [ ] Data ownership and lifetime are described.
- [ ] Startup, shutdown, and failure paths are covered when relevant.
- [ ] Threading assumptions are explicit.
- [ ] Generated data and source data are distinguished.
- [ ] Trade-offs and rejected alternatives are recorded.
- [ ] Open questions have owners or resolution criteria.
- [ ] Related documents and ADRs are linked.
- [ ] The last-reviewed date is present.

## Keeping docs synchronized

Update architecture documentation in the same change when implementation:

- adds a cross-module dependency;
- moves ownership between modules;
- changes a lifecycle or threading model;
- changes a persistent or public data format;
- exposes backend-specific knowledge;
- adds a new program, service, module, or project type;
- supersedes an accepted ADR.

Small private refactors that preserve all documented behavior do not require architecture updates.

## Avoiding common documentation failures

- Do not describe aspirations as implemented behavior. Mark them `Proposed` or `Planned`.
- Do not copy code structure into diagrams without explaining ownership.
- Do not create multiple documents that claim authority over the same boundary.
- Do not use vague terms such as manager, system, or core without defining responsibility.
- Do not hide unresolved design conflicts behind TODO notes; create an ADR or open question.
- Do not let module README files become task trackers.
