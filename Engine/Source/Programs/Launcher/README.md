# Launcher

Scope: implemented module contract. Owner: Launcher. Reviewed: 2026-11-07.

Launcher is the one production composition/entry program. Private FoundationHost owns
upstream IApp/entry adaptation, NativeInputAdapter, read-only cooked-byte worker and
bounded evidence export. Bootstrap owns the application source across resets; Runtime
borrows it.

Detach callbacks, cancel/drain and join before backing ownership ends. Debug opt-in
controls exercise actual reload/reset/shutdown; they are private diagnostics, not
Runtime source IO. Export uses two 256-KiB blocks; loss counts make affected evidence
Inconclusive.

Windows generation does not probe Android prerequisites.

Detailed behavior: [maintained contract](../../../../Docs/Architecture/Contracts/input.md).

## Module ownership

Launcher owns composition and private host/input/read-only-byte adapters; The Forge owns the window and outer loop.

## Module contract

The owning [contract source](Private/FoundationHost/NativeInputAdapter.h) defines the callable surface and lifetime.

## Module errors

Input acquisition failure, IO admission pressure and sink failure remain explicit. Lost required diagnostics make lifecycle evidence Inconclusive.

## Module compatibility

The upstream pin is untouched. Full acceptance markers have bounded host storage; the
legacy events array remains and critical/counter export fields are additive. Authority:
[accepted decision](../../../../Docs/Architecture/Decisions/0019-use-private-native-input-adapters.md).

## Accepted component observation target (implementation pending)

[ADR-0027](../../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
permits routing opt-in JETENGINE_COMPONENT_PROBE / debug.jetengine.component_probe
through existing private diagnostics to project composition. Reject simultaneous
resource/component probes; ordinary startup stays unchanged. The source still
outlives sessions/checked views. No new native include, Forge capability, simulation
owner or phase is authorized. Bounded export/loss semantics remain. Production
component observations are future evidence, separate from existing reports.
