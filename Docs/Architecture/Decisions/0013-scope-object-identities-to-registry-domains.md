# 0013: Scope object identities to nonreused registry domains

- Status: Accepted
- Date: 2026-10-31
- Decision owners: ObjectRuntime, EngineRuntime, Framework/Project consumers, Windows/Android build and verification owners; repository owner accepts the decision
- Scope: ObjectId layout, ObjectTable domain issuance and validation, runtime diagnostic identity formatting and consumer migration
- Supersedes: ADR-0011's two-field ObjectId layout and process-uniqueness claim; narrowly clarifies dependency-rule no-hidden-global wording for a documented identifier issuance counter only
- Superseded by: none

## Acceptance record

- Accepted: 2026-10-31 by the repository owner / task requester for every listed affected-owner scope.
- Evidence: `Tôi chấp nhận ADR 0012–0018 và đề xuất sửa Constitution II.`
- Confirmation: the requester subsequently authorized correction of all seven analysis findings and synchronization of the decisions/Constitution, while explicitly excluding production implementation.
- Implementation status: not implemented by this documentation change. Historical conditional/proposal wording below describes the reviewed design; the Accepted status governs authority. Native builds, capability proofs and device acceptance remain required tasks.

## Context

[Review R03](../Reviews/2026-10-31-aaa-architecture-review.md) confirms that two ObjectTables can issue the same `{index, generation}`. A handle from the first may resolve an unrelated object in the second. A replacement session recreates its table and slot generations, so delayed work or retained handles can also alias a later session. The current single-table session contract records this limitation but cannot support context-safe asynchronous loading or multiple session tools without a stronger identity domain.

The duplicate-registration bug is related but distinct: one instance must not acquire two simultaneous registrations even when handles become domain-scoped. Domain validation does not replace an object-to-owner registration guard.

## Decision drivers

- Permanently reject stale and foreign-table handles, including table destruction/recreation and reused allocator addresses.
- Keep validation local to the receiving table, without a global object registry or service locator.
- Use identical value semantics on Windows x64 and Android ARM64.
- Preserve explicit destruction and separate runtime identity from persistent/asset identity.
- Avoid coupling this correction to the deferred conversion of World into Object.

## Considered options

1. Keep two-field IDs and require callers to remember every session/table context.
2. Add a nonreused registry domain to ObjectId and validate it before looking up a slot.
3. Use table addresses or random UUIDs as the sole runtime identity.

## Decision

Choose option 2.

1. **Use a 128-bit value identity.** `ObjectId` has `uint64_t domain`, `uint32_t index` and `uint32_t generation`, in that logical order. Domain and generation zero are invalid; zero-initialized IDs remain invalid. Equality and hashing include every field. The intended native size is 16 bytes, pinned on supported PC/Android toolchains; native memory bytes are not a stable serialization format.
2. **Give each ObjectTable one immutable domain.** Every normal table constructor obtains a fresh nonzero domain before issuing identities. The domain is never shared with another table, reused after teardown or reset by session restart. Table move/copy remain forbidden. All create/register paths stamp the table domain; resolve/destroy/unregister validate domain before index/aliveness/generation and do not inspect foreign slots.
3. **Issue domains with one documented process counter.** A process-lifetime monotonic atomic `uint64_t` dispenser is private to ObjectRuntime and uses only the standard library. It issues identifiers, owns no objects and exposes no ambient table or resolver. This explicit, narrow identifier-issuance facility follows the existing process WorldId precedent and is the only no-hidden-global clarification proposed here, effective only after acceptance. It is not permission for mutable global game state. All tables use that dispenser; there are no resettable/injectable alternative issuers that could create overlapping domains. Relaxed atomic issuance is sufficient for uniqueness; it does not make ObjectTable operations thread-safe.
4. **Fail closed at exhaustion.** Do not wrap a domain to zero or a previously issued value. Once the last valid domain is issued, construction of another table reports failure through the owning creation path and issues no handles. Slot generations retain the existing retirement-at-saturation rule rather than wrapping. Test seams must exercise exhaustion without resetting the production dispenser or reusing a real domain.
5. **Keep references contextual.** Domain IDs are process-local runtime values, not network GUIDs, AssetIds, stable TypeIds or save-game keys. Work returning after a session transition must resolve through the intended live session/store; a mismatched domain is rejected. The ID alone keeps neither the table nor an object alive. No operation searches all registries to discover an owner.
6. **Enforce one instance and one live binding.** Object stores its full issued ObjectId plus the owning registration binding needed for duplicate checks. Register rejects an instance already owned/registered anywhere, without rewriting its current ID. Unregister clears that binding only on successful release by the issuing table. This is the invariant-preserving guard also required by [ADR-0012](0012-restrict-object-mutation-authority.md), not a reason to expose registry control to games.
7. **Preserve unrelated identity models.** World keeps its current WorldId and EntityId retains its present world-tag/index/generation representation. Do not implement ADR-0011 stage 3, register World, widen EntityId or move transform flags as part of this change. If stage 3 later acquires its required consumer, a fresh layout/size decision must account for a full 16-byte ObjectId rather than assuming ADR-0011's former 8-byte field.
8. **Keep dependency and thread rules.** ObjectRuntime remains L2 and depends only on Core/standard library; EngineRuntime and consumers depend downward. The dispenser is the only concurrent primitive introduced. Creation, resolution and destruction on a table still obey its owner-thread contract and the mutation capabilities of ADR-0012 when that decision is accepted.

## Rationale

A table-owned domain makes foreign-handle rejection independent of slot occupancy and allocator address reuse. A monotonic 64-bit issuance space has an explicit exhaustion policy and no probabilistic collision claim. It adds one integer comparison to resolution without installing an object directory or making object lifetime implicit.

## Consequences

### Positive

- Two tables, two successive sessions and same-address table reconstruction cannot resolve one another's handles accidentally.
- All validation remains local and deterministic; old handles stay inert value objects.
- There is no change to Forge containment, GC policy, entity storage or World ownership.

### Negative

- ObjectId doubles from 8 to 16 bytes, changing public C++ layout and increasing reference storage/copy cost.
- Every aggregate initialization, equality/hash helper, diagnostic formatter and compile-size test must migrate.
- A small amount of explicitly documented process-wide issuance state exists; it requires an exhaustion test and cannot be reset between tests.
- Future stage-3 EntityId size assumptions must be recalculated; this ADR does not promise a 16-byte EntityId after that future migration.

### Follow-up work

- [ ] Accept the decision before altering ObjectId or introducing the dispenser.
- [ ] Update ObjectRuntime public contract, module/layer docs, relevant ADR lineage and both platform consumers atomically.
- [ ] Inventory raw ObjectId persistence assumptions; replace them with stable content identity before approving any persistent format.

## Validation

- Both MSVC and Android NDK Clang compile value layout, invalid-default, equality/hash and public-contract consumers; require 16-byte ObjectId on supported targets.
- Two simultaneously live tables with identical slot index/generation reject one another's IDs for every operation; no mutation or accidental pointer resolution occurs.
- Destroy a table, reconstruct another in the same memory, issue the same slot/generation and confirm the retained ID is rejected. Repeat session reset tests with delayed completion values.
- Concurrent domain issuance produces no duplicates; an isolated test-only exhaustion model fails closed without touching/resetting the production issuance counter.
- Existing slot retirement/reuse tests retain every prior ID and reject all of them; duplicate registration across domains leaves the first ID/owner binding unchanged.
- Run all native headless suites in Windows Debug/Release/Automation and Android Debug/Release; execute the ObjectRuntime/session suites on native ARM64. Existing surface recreation must preserve a session's domain, while a full session reset produces a new one. Record unavailable device legs as deferred.

## Migration and removal

First accept the layout and narrowly documented counter policy. Update every constructor/consumer/diagnostic in a single buildable migration; no fallback that fills a missing domain from the current session is permitted. Retain default-invalid behavior. No released persistent or network format is migrated because ObjectId is forbidden as such a format; discovering a real persisted consumer blocks the change until that format has its own migration decision. Removal or narrowing needs a superseding ADR, explicit consumer migration and proof foreign/stale references remain rejectable; domain reuse is not an acceptable rollback technique.

## Revisit conditions

Measured 16-byte reference traffic becomes a bottleneck; dynamic modules duplicate the issuance facility; cross-process references become a real consumer; or World stage 3 is opened. Such work may choose a new representation but must preserve domain separation rather than silently discarding it.

## References

- [Constitution](../../../.specify/memory/constitution.md), principles I, III, IV, V and VI.
- [ADR-0011](0011-object-runtime-and-owned-object-model.md), ObjectId and deferred stage 3.
- [ADR-0012](0012-restrict-object-mutation-authority.md), owner-control and close access proposal.
- [Runtime layers](../09-runtime-layers.md), L2 ownership and downward dependencies.
- [Remediation review](../Reviews/2026-10-31-aaa-architecture-review.md), R03 and identity contract guidance.
