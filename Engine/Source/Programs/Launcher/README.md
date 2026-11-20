# Launcher

Scope: implemented module contract. Owner: Launcher. Reviewed: 2026-11-12.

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

## Component observation selection (T089)

[ADR-0027](../../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
authorizes routing opt-in JETENGINE_COMPONENT_PROBE / debug.jetengine.component_probe
through existing private diagnostics to project composition. Reject simultaneous
resource/component probes; ordinary startup stays unchanged. The source still
outlives sessions/checked views. No new native include, Forge capability, simulation
owner or phase is authorized. Bounded export/loss semantics remain. Production
component observations remain separate from existing reports. The default-false
SourceBootOptions::componentProbe now reaches both project factories through the
bootstrap. Conflicting resource/component flags reject before factory entry;
component selection requires LevelStreaming. Native flag reading uses the existing
diagnostic-build guards and adds no native include or upstream change.

In this opt-in, long existing opening/census context is retained as bounded
Probe.ContextPart groups instead of truncated Core messages. Other probe modes
and ordinary observer callbacks keep their original protocol. Group loss remains
explicit; complete native/headless observations are separate from production
acceptance.

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented without adding any new FoundationHost capability.**

`Launcher`/`FoundationHost` wires the Feature 015 catalog/provider/runtime selection contracts and opt-in Debug mesh-model probe flag (`JETENGINE_MESH_MODEL_PROBE` / `debug.jetengine.mesh_model_probe`) while keeping `CookedContentByteSource` as the exact read-only foundation IO adapter and preserving Feature 014 `componentProbe` and legacy startup behavior.

Authority: [ADR-0028](../../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Scoped evidence: [production](../../../../specs/015-mesh-model-composition/evidence/production.md) and [traceability](../../../../specs/015-mesh-model-composition/evidence/traceability.md).
