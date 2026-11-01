# Sandbox

- Project type: Sandbox
- Status: implemented typed content and native input consumer; P1 final validation remains open
- Purpose: first real consumer used to validate public Engine and Framework contracts

The Sandbox must behave like an external game project. It must not include The Forge, use private module headers, or host reusable engine implementation.

Project.psd1 selects its factory and native cooked content from Scene.jetsrc.
World open requests scoped mesh/texture/material demands asynchronously; close
releases them. Production extraction emits194 drawables (192 grid items plus
the two depth witnesses). Declared common UnlitColor shaders and indexed geometry
replace built-in geometry. The same engine/Launcher sources build ContentValidation.

Input interpretation stays here. Keyboard movement is game-owned; mouse drag
and the first selected touch activation steer the viewpoint. Ordered events
preserve a complete drag between ticks even when final held/contact state is
empty. Contact cancellation, new activations and discontinuities do not create
a position jump. No-input frames perform no viewpoint write. Source-independent
steering tests and actual source/commitment/consumer scenarios are separate.

<!-- module-contract-v1 -->
## Module ownership

Sandbox owns sample-specific viewpoint/input rules and selection of its cooked scene.

## Module contract

The owning [contract source](Source/Sandbox/Public/SandboxGameInstance.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Failed content/session startup propagates failure. Loading resources are not reported as rendered; closed World scopes reject new requests.

## Module compatibility

The project consumes the same engine as ContentValidation, selects assets by authored IDs and adds no project literals to generic Renderer/Launcher code. Authority: [accepted decision](../../Docs/Architecture/Decisions/0016-versioned-cooked-assets-and-async-residency.md).
