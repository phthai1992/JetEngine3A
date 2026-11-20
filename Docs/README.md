# JetEngine documentation

Scope: current engineering navigation. Owner: repository maintainer. Reviewed: 2026-11-12.

JetEngine implements one engine-owned simulation World, explicit typed identities,
bounded scoped content/GPU lifetimes, native input, checked gameplay and direct
Level authoring/streaming with extensible components, Level-v3/opt-in v4 composition,
sectioned meshes (`JETMESH2`), and prepared single-owner models.
Sandbox and ContentValidation are independent consumers
with Legacy, PlayObjects and LevelStreaming compositions on Windows/Android.

| Task | Start here |
| --- | --- |
| Understand capabilities | [Overview](Architecture/01-architecture-overview.md) |
| Discuss next user-facing capabilities | [Proposed workflow roadmap](Plans/engine-user-workflow-roadmap.md) |
| Place a responsibility | [Runtime layers](Architecture/09-runtime-layers.md) |
| Find owner/allowed dependency | [Module map](Architecture/02-module-map.md), [rules](Architecture/03-dependency-rules.md) |
| Implement a public behavior | Owning module README and [current contracts](Architecture/Contracts/README.md) |
| Review lifetime/recovery | [Lifecycle](Architecture/04-runtime-lifecycle.md) |
| Find a binding decision | [ADR index](Architecture/Decisions/README.md) |
| Build/run | [Windows](Build/Windows.md), [Android](Build/Android.md) |
| Author/migrate content | [Level guide](Guides/level-authoring-and-migration.md) |
| Author components | [Component guide](Guides/component-authoring.md) |
| Author sectioned meshes & models | [Mesh and model guide](Guides/mesh-and-model-authoring.md) |
| Interpret tests/receipts | [Validation](Validation/README.md), [resource profile](Validation/resource-budgets.md) |
| Maintain Spec Kit | [Tooling guide](Guides/spec-kit-maintenance.md) |
| Audit intent/acceptance/follow-ups | [Historical features](../specs/README.md) |

The constitution governs policy and its authority order. Accepted ADRs record
decisions; layers/ownership/contracts explain current responsibilities. Read only
relevant topics and decisions. Historical plans/checkpoints never override them.
Planned Platform/PhysicsCore/AudioCore/CharacterFramework/ScriptingFramework remain
visible in the map; World:Object stage 3 stays deferred.

Ordinary search excludes reconciled features 001–013 and dated design/review bodies.
Files stay at original paths; future features remain visible. Full audits use
`git ls-files`. For an explicit historical investigation:

```powershell
rg --no-ignore -n --glob '*.md' 'ObjectId' specs/008-object-runtime-core
```

Historical Windows/MuMu delivery is scoped evidence, not physical ARM64, TSan,
thermal/battery or OS TERM/INIT acceptance. Follow the history register for remaining
observations; never turn Deferred/Inconclusive into Passed during editorial work.

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented and verified in scoped Windows D3D12 + selected MuMu Android Vulkan Debug coverage; physical ARM64, OS TERM/INIT, thermal/FPS, and TSan remain outside scope.**

Feature 015 delivers `JETMESH2`/`JETCOOK3` sectioned meshes, per-slot material overrides with `InstanceOverride > ModelNode > MeshDefault` resolution, `.jetmodel` (`Model-v1`), opt-in Level semantic schema `4`, prepared single-owner model composition, independent `Sandbox`/`ContentValidation` consumers, and complete layout/production/visual evidence. Existing component/Level-v3, `Legacy`, and `PlayObjects` workflows remain unchanged.

Authority: [ADR-0028](Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Current guides, contracts, and validation scope start at [mesh and model authoring](Guides/mesh-and-model-authoring.md), [Feature 015 traceability](../specs/015-mesh-model-composition/evidence/traceability.md), and [history register](../specs/README.md).
