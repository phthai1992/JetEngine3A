# 0004: Use The Forge application host at a private Launcher boundary

- Status: Accepted
- Date: 2026-08-02
- Decision owners: JetEngine project
- Scope: Windows process entry, FoundationHost, and device-reset lifecycle
- Supersedes: 0002 only for the permitted The Forge include path
- Superseded by: 0006 for the math gateway; 0016 with Constitution 4.0.0 only for the additional private read-only cooked-byte role; 0019 only for the thin Android entry and private native input acquisition

> Lineage note (2026-08-06): ADR-0006 partially supersedes only this ADR's
> absolute public-Forge-type wording for the exact
> `Engine/Source/Runtime/Core/Public/Math.h` exception. FoundationHost remains a
> private application/lifecycle boundary, and every ownership, lifetime,
> Windows host, reset, and shutdown decision below remains authoritative.

> Lineage update 2026-10-31: ADR0016 and Constitution 4.0.0 add only the private IFileSystem cooked-byte adapter. All loop, window, reset and public-type containment decisions remain in force.

## Context

JetEngine selects The Forge's IApp lifecycle for its first Windows entry path.
The Forge owns the process entry, window, event loop, resize behavior, and graphics
device-reset sequence. A JetEngineApp derived from IApp must therefore exist outside
the graphics translator, while Foundation types remain private to JetEngine.

ADR-0002 correctly established ForgeBackend as the only graphics translation
module. Its original single-path include rule does not allow the required private
application host.

## Decision drivers

- Use The Forge's supported Windows entry and lifecycle without duplicating its
  event loop.
- Keep process composition separate from ForgeBackend graphics translation.
- Keep Framework, Projects, Runtime public contracts, and all public headers free
  of The Forge types.
- Follow The Forge's supported device-reset behavior in v1.

## Considered options

1. Write a JetEngine-owned main and native window loop.
2. Put IApp hosting inside ForgeBackend.
3. Permit one private Launcher host while retaining the backend boundary.
4. Treat device loss as a JetEngine-controlled process shutdown.

## Decision

Engine/Source/Programs/Launcher/Private/FoundationHost/** is the sole additional
private integration boundary permitted to include The Forge. It may:

- implement JetEngineApp derived from IApp;
- invoke the one application-entry macro;
- set host window defaults;
- convert host lifecycle/input values to JetEngine-owned values; and
- use private host controls needed to run the selected lifecycle.

It must not create a public header, expose a Forge type, become a graphics
translation layer, or be included by Runtime, Framework, or Project code.
ForgeBackend remains the only module that translates JetEngine graphics contracts
to The Forge renderer objects.

For a The Forge device reset, JetEngine follows the upstream Windows lifecycle:
Unload(RELOAD_TYPE_ALL) -> Exit -> window recreation -> Init -> Load. The old
runtime session begins shutdown in Unload: game/World state ends before
surface/graphics release. Exit finalizes durable services; a successful subsequent
Init creates a new session and World. Resize/reload remains distinct and preserves
the current session and World.

## Consequences

### Positive

- The first entry uses The Forge's supported platform lifecycle.
- A device reset uses the upstream recovery sequence instead of a duplicate
  JetEngine recovery loop.
- Foundation knowledge remains contained in two auditable private boundaries.

### Negative

- JetEngineApp and EngineRuntime must support a fresh session after each
  Exit -> Init reset cycle.
- Device reset is visible as a session restart, not as resize preservation.
- The additional exception requires a constitutional change and stronger
  forbidden-include validation.

## Verification

- The boundary checker permits The Forge headers only in ForgeBackend/Private/**
  and Programs/Launcher/Private/FoundationHost/**.
- A build/link check proves exactly one application-entry macro is present.
- Automated device-reset injection records game/World shutdown before old surface
  release, then a new Init/Load, a new World identity, and no Forge type in public
  headers.
- Resize validation proves that this reset behavior is not used for normal resize.

## Migration or removal strategy

If JetEngine replaces the selected foundation host, remove FoundationHost from the
permitted-boundary rule, add a superseding ADR, and delete the private host
exception. ForgeBackend and its public-boundary guarantees remain in force.
