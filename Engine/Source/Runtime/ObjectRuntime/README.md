# ObjectRuntime

Scope: implemented module contract. Owner: ObjectRuntime. Reviewed: 2026-11-07.

ObjectRuntime implements explicit typed ownership and class construction. Clients
request; owner capabilities apply. ObjectId is 16 bytes with nonreused domain and
generation.

Admission reserves before constructors and validates a noexcept binder before
publication. Closed/foreign identities never resolve to reused storage. No GC, RC,
property reflection, codegen, global resolver or per-object tick.

World:Object stage 3 is deferred. Gameplay vocabulary remains reserved for Framework.

Detailed behavior: [maintained contract](../../../../Docs/Architecture/Contracts/object-runtime.md).

## Module ownership

ObjectRuntime owns typed object identity and table ownership; clients request destruction and only the sequencer applies it.

## Module contract

The owning [contract source](Public/ObjectTable.h) defines the callable surface and lifetime.

## Module errors

Foreign/stale domains fail resolution; wrong-thread or expired apply/close capabilities reject without granting authority. Duplicate registration does not create a second owner.

## Module compatibility

ObjectId remains domain-scoped and16 bytes. There is no tracing GC, reflection, code generation or World:Object stage 3. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0013-scope-object-identities-to-registry-domains.md).
