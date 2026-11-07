# ForgeBackend

Scope: implemented module contract. Owner: ForgeBackend. Reviewed: 2026-11-07.

ForgeBackend privately translates GraphicsRHI to the pinned Forge graphics
implementation. Native resources/window conversions never enter general public
contracts. Launcher selects/injects the device.

Track generation-qualified handles, submission serials and incomplete fences; failed
waits retain resources for explicit retry. Surface reset recreates only presentation
when requested; steady-state pressure must not force WaitIdle.

Detailed behavior: [maintained contract](../../../../Docs/Architecture/Contracts/rendering.md).

## Module ownership

ForgeBackend owns private translation to pinned upstream graphics and actual native completion/retirement.

## Module contract

The owning [contract source](Public/ForgeGraphicsDevice.h) defines the callable surface and lifetime.

## Module errors

Native failures never imply fence completion. Unsupported features and admission pressure propagate typed results; ambiguous submission retains resources conservatively.

## Module compatibility

Upstream7443530ef7e888771f307de74b7872becfd64450 stays unmodified. Backend pointers and
native types remain private and are never serialized as AssetId. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0015-gpu-resource-retirement-and-binding-contracts.md).
