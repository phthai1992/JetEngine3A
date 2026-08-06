# 0002: Isolate The Forge behind a backend

- Status: Accepted (partially superseded)
- Date: 2026-08-02
- Decision owners: JetEngine project
- Scope: Engine graphics integration
- Supersedes: none
- Superseded by: 0004 for the private FoundationHost application-entry exception; 0006 only for the exact Core public math gateway and eight alias-only types

> Lineage note (2026-08-06): ADR-0006 partially supersedes only this ADR's
> absolute public-Forge-type and sole-private-include wording for the exact
> `Engine/Source/Runtime/Core/Public/Math.h` exception. This accepted decision's
> graphics translation, backend ownership, and all non-math containment rules
> remain authoritative.

## Context

The Forge supplies the intended graphics foundation, but exposing its types across JetEngine would couple gameplay, assets, and rendering policy to one external API and repository layout.

## Decision drivers

- Use The Forge as the primary graphics foundation.
- Preserve an engine-owned public graphics vocabulary.
- Permit controlled upgrades and local patches.
- Prevent backend types from leaking into Framework and Projects.

## Considered options

1. Allow any Engine module to call The Forge directly.
2. Let RenderCore expose The Forge types publicly.
3. Introduce `GraphicsRHI` contracts and a private `ForgeBackend` adapter.

## Decision

Store The Forge at Engine/Foundation/TheForge. ForgeBackend is the only graphics
translation module that may include its headers directly. ADR-0004 adds the sole
private FoundationHost application-entry exception; it does not permit any other
module to include The Forge. Public JetEngine APIs use engine-owned descriptors,
identifiers, handles, and error types.

## Consequences

### Positive

- Upstream changes have a contained impact.
- Framework and game projects remain renderer-backend independent.
- Tests can validate public graphics contracts without constructing game objects.

### Negative

- Descriptor and handle translation must be implemented.
- Some The Forge features may require deliberate public-contract evolution.

### Follow-up work

- [ ] Define the minimal GraphicsRHI capability set before GPU implementation.
- [ ] Document resource lifetime and synchronization ownership.

## Validation

Automated checks should reject The Forge includes outside ForgeBackend/Private/**
and the ADR-0004 FoundationHost path. Public-header review must confirm that no
Forge types cross the boundary.

## Revisit conditions

Revisit if The Forge becomes JetEngine-owned source with a deliberately unified public API.
