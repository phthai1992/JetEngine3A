# ObjectRuntime — L2 Object Runtime

Implemented explicit ownership, construction by name and class identity under
ADR0011, restricted mutation authority under accepted ADR0012, and registry
domains under accepted ADR0013. ObjectRuntime depends only on Core and the
standard library. It has no foundation math capability or foundation include root.
Gameplay vocabulary remains reserved for Framework; no actor, pawn, controller,
game mode or camera semantics belong in this module.

ADR-0024 adds generic default-accept admission and destroy-request hooks plus
CreateInitialized(factory, binder, out). One table admission guard spans native
construction, the noexcept binder, validation, commit and unwind. Nested
Create/Register rejects before construction. Bookkeeping is reserved before
callbacks; failed factory/binder/admission leaves out unchanged, burns any issued
candidate generation and delivers no gameplay callbacks. Ordinary owned Create
and external Register consult the same admission hook. Framework's final hooks
reject raw publication and route normal destroy requests to logical ending;
ObjectRuntime knows no PlayObject type and dispatches no lifecycle.

`ObjectTable` is the owned store. Its owner retains the store and `ObjectControl`;
clients receive copyable `ObjectAccess` values supporting create, resolve,
destruction requests and counts. A client cannot flush, unregister, destroy
immediately or recover control. Creating an independent store grants authority
for that independent store only. EngineRuntime exposes no session store/control.

`ObjectControl` issues non-copyable/non-movable apply/close scopes on the store's
owner thread. Nested scopes are inactive and cannot extend an epoch. A close
scope issues `ObjectCloseAccess`, whose copies carry the same store/thread/epoch.
EngineRuntime expires it when OnWorldClosing returns, before flushing object
requests and freeing the World. It can destroy an existing owned object at once;
it cannot create control or flush the store. Wrong-thread and expired use fails
in every build. The value is a borrow and must not outlive the session store.

Creation and registration reject before invoking constructors/factories during
apply, close and shutdown. Destructors may enqueue destruction of existing owned
objects; the outer flush consumes those requests in the same finite drain.
Reentrant flush is serviced by that outer operation. Finite admitted object count
bounds the work set, not the CPU duration of user destructors. Session shutdown
closes admission; failed-start cleanup uses temporary scopes and drains objects,
so a later initialization attempt can populate normally.

`ObjectId` is a 16-byte `{domain64,index32,generation32}` value. Domain and
generation zero are invalid. Equality/hash include all fields. Every store uses
one immutable nonzero domain issued by ObjectRuntime's process-lifetime monotonic
atomic counter. That counter issues IDs only; it owns no objects and provides no
global resolver. It never resets or wraps. Exhaustion yields an unusable store
that issues no handles; EngineRuntime reports InitializationFailed. Tests use an
isolated exhaustion model, never reset/inject the production dispenser. Resolution
checks domain before any slot, then index/aliveness/generation. Saturated slot
generations retire rather than wrap. IDs keep nothing alive and are not a
persistent/network/content format.

Owned objects use Core::Owned and release through owner apply. External instances
use owner-only Register/Unregister: one instance has one binding, duplicate
registration in any store rejects without identity/count mutation, and the owner
must unregister before destroying the instance. Store teardown diagnoses leftover
registrations with type/domain/index/generation, clears their bindings and leaves
the external memory owned by its original owner. Owned teardown closes admission
and releases remaining objects in reverse creation order. A clean session ends
with zero live/pending objects. Resolve returns a borrow until the next release
boundary; retaining a raw pointer past it or directly deleting it is unsupported.

ClassInfo remains name/parent/size/optional factory; ClassRegistry is an explicit
name map. There is no GC, property reflection, code generation, reference-counted
ownership, global object directory or per-object tick. World:Object stage3 is
still deferred; World storage and EntityId are unchanged.

Verification: ObjectRuntimeTests, runtime ObjectShutdownTests, the Sandbox real
session consumer, and `Tests/Architecture/verify-object-access-contracts.ps1`
(positive and intended-negative MSVC/NDK consumers). The shared catalog declares
both native inventories; `Tests/Validation/run-validation.ps1` binds execution to
source/configuration/artifact hashes. Device evidence uses the requester's MuMu
exception for this run; it makes no physical ARM64 claim. P1 closure remains open
until the complete matrix in specs/010-architecture-remediation passes.

Authority: Constitution4.0.0; accepted ADR0012–0018; the exact Core math gateway
`Engine/Source/Runtime/Core/Public/Math.h` and header
`Common_3/Utilities/Math/MathTypes.h` remain governed by ADR0006. Public graphics,
renderer, resource, command, swapchain, window, Android-native, application-host
and other non-math foundation exposure remain forbidden here.

<!-- module-contract-v1 -->
## Module ownership

ObjectRuntime owns typed object identity and table ownership; clients request destruction and only the sequencer applies it.

## Module contract

The owning [contract source](Public/ObjectTable.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Foreign/stale domains fail resolution; wrong-thread or expired apply/close capabilities reject without granting authority. Duplicate registration does not create a second owner.

## Module compatibility

ObjectId remains domain-scoped and16 bytes. There is no tracing GC, reflection, code generation or World:Object stage3. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0013-scope-object-identities-to-registry-domains.md).
