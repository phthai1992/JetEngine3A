# 0001: Separate Engine, Framework, and game Projects

- Status: Accepted
- Date: 2026-08-02
- Decision owners: JetEngine project
- Scope: repository organization and dependency direction
- Supersedes: none
- Superseded by: none

## Context

JetEngine needs a technical runtime built on The Forge, reusable gameplay concepts, and independently authored games. Combining these concerns would make graphics upgrades affect gameplay and encourage game-specific behavior to leak into reusable code.

## Decision drivers

- Keep The Forge integration replaceable and contained.
- Allow multiple games to consume one engine distribution.
- Make reusable gameplay concepts independent of any specific game.
- Keep project content, configuration, and generated output isolated.

## Considered options

1. Develop all code directly inside The Forge.
2. Keep Engine and Framework together, with separate game projects.
3. Separate Engine, Framework, and Projects at repository level.

## Decision

Use three explicit top-level product areas:

- `Engine` owns technical runtime capabilities.
- `Framework` owns reusable gameplay semantics.
- `Projects` owns individual games.

Dependencies point from Projects to Framework to Engine, never in reverse.

## Consequences

### Positive

- Ownership is visible from repository structure.
- Games can be created without editing Engine or Framework.
- Framework can be tested as a consumer of public Engine contracts.

### Negative

- Some features require translation between technical and gameplay representations.
- Boundary discipline adds early documentation and module work.

### Follow-up work

- [ ] Define module manifests when the build system is selected.
- [ ] Add automated dependency checks when source implementation begins.

## Validation

A game project must be removable without changing Engine or Framework. Engine must configure without discovering project-specific headers.

## Revisit conditions

Revisit if JetEngine becomes a single-game codebase with no reusable engine distribution goal.
