# Object runtime contract

Scope: L2 identity and explicit ownership. Owner: ObjectRuntime. Reviewed: 2026-11-07.
Authority: ADR-0011, ADR-0012, ADR-0013 and ADR-0024 in the [decision index](../Decisions/README.md).

[ObjectTable](../../../Engine/Source/Runtime/ObjectRuntime/Public/ObjectTable.h)
owns typed objects in owned mode, or registers externally owned instances. Its
owner keeps ObjectControl; clients receive ObjectAccess for construction,
resolution and destruction requests. Clients cannot flush, unregister or recover
control. Resolve returns a borrow ending at release; direct deletion is unsupported.
External owners must unregister before destroying their instances.

ObjectId is a 16-byte domain64/index32/generation32 value. A process-lifetime
monotonic atomic dispenser issues domains without owning objects or providing a
resolver. Zero is invalid; domains never reset/wrap. Resolution checks domain
before indexing storage. Saturated slot generations retire permanently. IDs keep
nothing alive and are not persistent content/network identities.

Owner-thread apply and close scopes cannot nest or extend epochs. Copied close
access expires at callback return before object flush and World release. Admission
closes before apply/close/shutdown constructors can execute. Existing destructor
requests drain through the outer finite flush; destructors deliver no gameplay
hooks. Wrong-thread and expired capability use rejects in every configuration.

CreateInitialized reserves native/bookkeeping capacity before factory/binder work.
One admission guard covers construction, the noexcept binder, validation, commit
and unwind. Nested creation/registration rejects before construction. Recoverable
factory failure or binder false leaves output unchanged and burns the candidate
generation. A binder exception escaping noexcept terminates. Generic admission
hooks let Framework reject unbound managed publication without L2 knowing gameplay.

ClassInfo remains explicit name/parent/size/optional factory; ClassRegistry is an
explicit name map. No GC, reference counting, property reflection, codegen or
global object graph is supplied. Stages 1/2 are implemented; World:Object stage 3
requires a real object-system consumer and separate execution. World and EntityId
layouts remain unchanged. See [module verification](../../../Engine/Source/Runtime/ObjectRuntime/README.md).
