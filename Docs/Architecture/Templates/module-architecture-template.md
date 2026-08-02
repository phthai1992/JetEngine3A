# <Module Name>

## Metadata

- Status: Planned | Active | Deprecated
- Owner: <team or person>
- Layer: Engine | Framework | Project | Program
- Last reviewed: YYYY-MM-DD
- Related architecture: <links>
- Related ADRs: <links>

## Purpose

One paragraph describing why the module exists.

## Owns

- <responsibility>
- <data or lifecycle>

## Does not own

- <neighboring responsibility>
- <implementation detail belonging elsewhere>

## Public contract

Describe concepts other modules may rely on. Do not list private helpers.

## Dependencies

### Allowed

- `<Module>`: <reason>

### Forbidden

- `<Module>`: <why this would violate the architecture>

## Data ownership and lifetime

Describe created data, identifiers, references, cleanup, and persistence.

## Lifecycle

Describe startup, update/reload, and shutdown ordering.

## Threading

State owning thread and thread-safety guarantees.

## Failure behavior

Describe errors, fallback, cleanup, and diagnostics.

## Testing boundary

Describe unit tests, contract tests, integration consumers, and required failure tests.

## Invariants

- <condition that must always remain true>
- <boundary that must never be crossed>

## Open questions

- [ ] <question and owner>
