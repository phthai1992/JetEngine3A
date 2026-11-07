# Component Lifecycle and Access Contract

Status: accepted Feature 014 target under ADR-0027; implementation and runtime
acceptance remain pending.

## 1. Hooks

PlayComponent supplies protected RuntimeResult-returning OnPrepare(), OnStart(),
OnUpdate(float), OnStop(PlayEndReason), OnRelease(), with default Success.
No hooks run from a native destructor or synchronously inside Add/Remove/Find.
Object construction may copy settings only.

PlayObject additionally receives OnCompose(ComponentBuilder&), once per owner.
The builder is call-borrowed and only admits its default component descriptions.
It grants no ordinary World/input/travel authority.

## 2. Initial and dynamic cohorts

Owner admission reserves owner plus automatic root before either constructor.
Admit them sequentially through the one ObjectTable; never recursively from its
binder. Return no public owner until both bind. A second-admission failure retains
the provisional owner and charges until safe disposal/reaping.

Initial dispatch:

1. Bind owner/root technical placement; admit declared components and OnCompose
   members with finite reserved keys/capacity.
2. Validate the complete initial graph and pure settings/dependencies.
3. Prepare parent-first, using creation order for ties.
4. Owner OnPrepare; its ordinary new additions are later-cohort work.
5. Keep the existing native BeginPlay-once boundary.
6. Start components parent-first, then owner OnStart.
7. Complete required Ready/settlement and publish atomically.

Declared members enter through the default-compatible Host ComposeObject hook,
using the charged created-owner mapping and two-pass builder placement described
in [Level contract](level-format.md). This is not a public Ready-lookup bypass.

On every managed OnTick, before game OnFrame/owner updates, freeze the eligible
sequence/due boundary and apply queued topology/preparation/start. New work
created in that dispatch cannot enter the frozen cohort. Candidate-origin
commands wait for commit and a later permitted boundary; rollback cancels them.

Positive-delta update: owner, then its Ready update-enabled components in stable
creation order. Component flags are independent of owner updateEnabled.
Zero-delta ticks still process admission/topology/removal and cleanup boundaries.

## 3. Access matrix

| Stage | Allowed | Denied |
| --- | --- | --- |
| Constructor/native binding | settings copy, internal binding only | identity-based gameplay, World/input/manager, author callbacks |
| Compose | limited builder adds/default root reference | ordinary World commands, travel, camera activation, retained builder |
| Prepare | own settings/placement operations, permitted inspection; ordinary additions deferred | borrowing merely Prepared components as Ready |
| Start | own state; previously started same-owner peers; owner Start sees all started defaults | unrelated unpublished observers, borrowing Pending owner through FindOwner |
| Update/Frame | normal checked operations under owner/candidate ceiling | widening via game/owner getters or saved views |
| Stop | cached own reads, copied inspection, restricted removal | additions, topology/lens/visual mutation, broader travel |
| Release | cached final values and local cleanup | World/input/manager commands |
| Borrow visitor | intersection with outer stage/issuer/ceiling | new authority, escaping T&, immediate cleanup |

Initial Ready exception: a target must have completed successful Start, belong to
the exact current owner/candidate and be observed from that owner's Start or a
later component Start. External observers remain Pending until publication.
This does not mark the native Level published early.
It also does not grant global World mutation: public camera selection/clearing
still rejects a Level candidate/cleanup ceiling. Component-local configuration
and same-owner Ready borrowing do not imply global camera authority.

## 4. Issuer validation

Add issuer kind + full component/owner identities to CallbackOrigin and issued
access payloads; validate hints only after bounds/full identity checks.
Every facade intersects its issuing key with the current outer invocation.

PlayLevelManager Resolve, PlayWorld/PlayLevel, Input, owner/component borrows and
all reacquired getters must reject an Ending issuer even while owner remains
Ready. A component cannot remove itself then call GetOwner/PlayGame to recover
command rights. Wrong-thread checks precede provider reads in every build.

No component receives an arena scope slot. World/Level/source validation arena
lifetimes and candidate/cleanup ceilings remain unchanged.

## 5. Removal and failure

Reserve teardown before logical Ending. Accepted removal immediately disables
further ordinary access/update/extraction, fixes the first cause and expires
issued authority. Repetition returns AlreadyEnding. Keys/bytes remain charged
until native reaping.

Behavior removal affects that member. Scene removal defaults RejectChildren;
explicit Cascade includes current and pending descendants, not owner or peers.
Root removal/rename/reparent/replacement rejects.

For a complete closing population, owners follow existing reverse admission;
each owner Stop precedes child-first/reverse-creation component Stops. Finish all
Stops before any Release. Release components child-first/root last, then owner;
detach non-root entities only, certify readiness, then dispose through existing
native safe points. Owner detach alone destroys the root Entity.

Entered Prepare requires one Release attempt; successful Start requires one Stop
attempt. Latch before entry; never replay attempts after exceptions/retry.
Initial required failure rolls back publication; dynamic Prepare/Start failure
ends only the new component. Non-root scene update failure ends its subtree;
root failure ends owner. Independent eligible peers continue where existing
severity permits. Failed owner/game callbacks keep their existing closure rules.

Unsafe cleanup retains provider/native owners and suppresses Tick/extraction,
replacement, flush and DestroyAll until certified drain. Safe author errors
remain reported after successful cleanup.

## 6. Bounds and evidence

Use the shared command cap and overflow-checked terminal reserve
R = 2*(maxObjects+maxComponents)+8+3*maxLevels in both arena and factory checks.
No monotonic sequence wraps. Reserved teardown capacity must remain available
even when normal admission is exhausted.

Required negative controls: second/root admission failure, self/peer removal,
saved manager after component removal, nested owner borrow, startup Ready
exception, candidate rollback, all hook exceptions, key reuse, terminal
counter exhaustion and unsafe native cleanup. Their exact task paths are in
[tasks](../tasks.md); writing this contract is not executing those tests.
