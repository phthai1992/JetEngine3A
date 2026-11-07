# GameFramework

Scope: implemented module contract. Owner: GameFramework. Reviewed: 2026-11-07.

GameFramework provides PlayGame/PlayObject/PlayWorld/PlayLevel and the private session
adapter. Ordinary authoring headers avoid native World/store/render roots; Host
integration is separate. Register each concrete class in OnConfigure; constructors have
no gameplay authority.

Prepare uses validated settings, Start follows BeginPlay, Update receives delta, then
Stop/Release are once-only with every Stop before Release. Update defaults off;
visibility and updates are independent. Use Find<T> checked borrows only within the
issuing callback.

Reacquire GetLevelManager each invocation. Session state survives main opens; object
refs never rebind. No second simulation owner, global resolver or reference counting.

Detailed behavior: [maintained contract](../../../Docs/Architecture/Contracts/gameplay-lifecycle.md).

## Module ownership

GameFramework owns the accepted PlayObject/PlayWorld/PlayGame authoring layer
and private native session adapter. The Engine retains its single World and
ObjectTable ownership. Concrete rules stay in Projects. The application source
owns a fixed no-RC validation arena and outlives supported uses of copied views.
No global provider, reflection, GC or simulation container is added.

## Module contract

The public [PlayObject](Public/PlayObject.h), [PlayGame](Public/PlayGame.h),
[PlayWorld](Public/PlayWorld.h) and [PlayLevelManager](Public/PlayLevelManager.h)
define ordinary authoring. Use the linked current gameplay/Level contracts for
invocation ceilings, once-only hooks, borrows and release certification.

## Module errors

Every operation returns RuntimeResult or a result structure whose non-result
fields are usable only on success. Check it before using the output. Callbacks
return errors; exceptions are contained at the adapter boundary. Failed object
updates end that object and let peers continue. Failed game/manager callbacks
close the logical population and report the original error. Checked native
cleanup can retain ownership until release is safe. Destructors dispatch no
gameplay callbacks.

## Module compatibility

[ADR-0024](../../../Docs/Architecture/Decisions/0024-playobject-and-playworld-gameplay-layer.md)
authorizes this module and the Engine seats while preserving
[ADR-0007](../../../Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md)
World ownership. Legacy factories/classes remain supported. New source/ABI
contracts require complete same-source Windows/Android rebuilds. PlayObjects
is opt-in; its tests and evidence cannot be replaced by Legacy results.
