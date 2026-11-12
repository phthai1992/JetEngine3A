# Feature 015 accepted target contracts

Date: 2026-11-12. Status: accepted targets under
[ADR-0028](../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md).
These files describe the accepted new behavior to implement, not existing executable support;
[current maintained contracts](../../../Docs/Architecture/Contracts/README.md)
remain authority for executable behavior today.

| Contract | Boundary |
| --- | --- |
| [Mesh content](mesh-content.md) | JETMESH2 source, JETCOOK3, slots/sections, key/DEPS and old bytes |
| [Model authoring](model-authoring.md) | Model-v1, Level-v4, host workflow, package/resident partition |
| [Runtime and rendering](runtime-and-rendering.md) | Checked public operations, provider inversion, admission and complete selection packets |
| [Lifetime and validation](lifetime-and-validation.md) | Limits/charges, observations, proof gates and acceptance oracles |

Read [data-model](../data-model.md) for relationships/state transitions,
[research](../research.md) for decisions/alternatives and [quickstart](../quickstart.md)
for current versus planned commands. No backend types, ObjectRuntime reflection,
GC, runtime importer or new module edge is authorized by this accepted target.
