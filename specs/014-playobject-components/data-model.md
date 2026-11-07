# Data Model: PlayObject Components

Status: accepted target model, not implemented/measured layout; [spec](spec.md) and
[ADR-0027](../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
govern scope. Values below are contract requirements, not measured allocations.

## Constraint dictionary

Tasks quote these constraints verbatim at the corresponding implementation step.

| ID | Constraint |
| --- | --- |
| C01 | key is ASCII [a-z][a-z0-9_]{0,63}; @-prefixed keys are reserved |
| C02 | updateEnabled defaults to false |
| C03 | owner is immutable and must match World and Level |
| C04 | ordinary scene parent defaults to @root and must belong to the same owner |
| C05 | local placement is finite TRS with a unit quaternion; initialize math values explicitly |
| C06 | creation, boundary and operation sequences never wrap; exhaustion rejects before publication |
| C07 | component phases are Pending, Prepared, Ready, Ending, Retiring; Prepared maps to public Pending |
| C08 | topology states are Queued, Succeeded, Failed, Cancelled; one pending operation per scene component |
| C09 | a new accepted operation evicts the previous terminal result; stale tokens never name a replacement |
| C10 | root key is @root; its Entity is borrowed from owner and cannot be independently removed |
| C11 | type keys are ASCII [a-z][a-z0-9_.-]{0,95}; dataVersion is a positive supported integer |
| C12 | component identity is native ObjectId plus qualified owner ref; record hints are not authority |
| C13 | 8192 components per World and 64 per owner include roots; types share the existing 128-type ceiling |
| C14 | 4096 commands, 4 MiB Framework metadata, 8 MiB requested native bytes and 64 KiB per native object remain aggregate caps |
| C15 | each custom data block is at most 16 KiB and depth 8; owner plus component custom data is at most 512 KiB per Level |
| C16 | canonical document is at most 1 MiB, depth 16 and 131072 nodes; all preparation owners share the existing 4 MiB plan pool |
| C17 | borrowed access expires with its callback and validates both captured issuer and current outer issuer |
| C18 | terminal reserve is R = 2*(maxObjects+maxComponents)+8+3*maxLevels using checked arithmetic |
| C19 | owner-local keys remain reserved until certified native reaping |
| C20 | ComponentRecord is at most 160 bytes and SceneMutationRecord at most 64 bytes on both native graphs |
| C21 | a v3 saved camera target must be an explicitly declared camera component of its named owner |
| C22 | diagnostic stage/message caps remain 31/95 UTF-8 bytes; complete component errors use bounded correlated parts |
| C23 | diagnostic group key is registry domain plus session-monotonic failure serial; it never resets on World travel or wraps |

The 8192/64 values are admission ceilings. They do not promise that arbitrary
64-KiB user objects can fill every count ceiling while also fitting the byte cap.
If the aligned aggregate metadata layout cannot fit, stop before implementation
adoption and obtain a reviewed correction; do not silently lower a documented
ceiling or raise a resource budget to pass validation.

## 1. Registered component type

Fields: process-lifetime ClassInfo reference, family (behavior/scene/mesh/camera),
optional stable authored type key/dataVersion and codec descriptor. Runtime
registration copies finite descriptors; it does not own ClassInfo/function code.

ClassInfo remains its existing four fields and ObjectId remains domain-qualified.
Runtime classes need their own declared metadata. Runtime registration and
authored codec registration are distinct and must agree on ClassInfo when both
are supplied. Apply C11/C13. No engine switch recognizes project type names.

## 2. ComponentSpawnDesc

Call-borrowed input fields:

- key: copied into owner-local immutable storage, C01/C19.
- updateEnabled: desired initial update flag, C02.
- optional ScenePlacement: parent ref and local placement, C04/C05. Absent means
  root/identity for spatial types; providing it for a behavior type rejects.
- user constructor settings/arguments: copied during initialized native creation,
  never retained as call-borrowed pointers.

Identity, ownership and authority cannot be supplied by caller-created keys.
Owner/root/command/type/byte reservations precede constructor entry.

## 3. PlayComponentRef and checked access

Public inert value: native component ObjectId, qualified owner PlayObjectRef;
private pool-record hint may accelerate lookup. Equality/authority use full
identities, not a key or hint alone (C03/C12).

Inspect copies state. Find returns result/ref/state plus an optional move-only
borrow. Its validation includes the existing application root, session/World/Level,
owner/component identity, type, callback epoch, issuer and candidate/cleanup
ceiling (C17). Refs pin nothing and are not serialized into Level content.

Reference-state mapping:

| Internal condition | Public state / access |
| --- | --- |
| Pending or Prepared | Pending; no borrow |
| Ready and eligible published scope | Ready; compatible borrow permitted |
| Ready before publication | Ready only to the permitted same-owner Start/earlier-started-peer observation; external observers remain Pending |
| Ending or Retiring | Ending; no ordinary borrow |
| Reaped exact identity | Expired; no borrow |
| Closed owner/application binding | Cancelled result; no replacement resolution |

## 4. ComponentRecord

Private compact fields: ObjectId, native pointer, owner record index/generation,
fixed key bytes, phase/hook-attempt flags, actual/desired update flags, creation
sequence/due boundary, requested native bytes, optional technical Entity binding
and root/retirement flags. Apply C01–C07, C12–C14, C19–C20.

Do not embed the existing large owner FailureSummary in every component.
Store a result code/stage identifier and reference a bounded shared diagnostic
witness; diagnostic export retains its own existing loss semantics.
Copied diagnostic inspection exposes matching static type metadata/key while the
record exists. First-failure/cleanup detail remains shared per World, never a
full message per component. Critical diagnostic groups use existing retention
with completeness/loss checks (C22).
The failure serial belongs to the session adapter, not reusable World/component
records; copied diagnostics carry the full C23 group key. Include its bytes in
application accounting, with no new per-component scope or global resolver.

Scene settings/final placement, mesh selection and lens values live in native
component payloads charged to the requested-native budget; settled matrices and
parent storage remain World-owned. No duplicate global component ObjectTable.

Owner plus root admission is a logical transaction over sequential native
admissions. A failed root admission retains a provisional retiring owner record
and charges until safe native reaping, even though no owner ref was returned.

## 5. SceneMutationRecord and token

Per-scene bounded record: pending target parent identity, rule, monotonic sequence,
outcome state/result code and flags. C06/C08/C09/C20 apply. Native target/generation
is checked again at apply; no raw parent pointer survives a callback.

Token: qualified component ref + operation sequence. Query is copied data, not a
borrow or lifetime claim. Terminal outcome remains until the next accepted
operation or reaping; an evicted token returns NotFound. No additional Level
history records or per-command unbounded allocations are created.
Owner QueryComponentOperation can inspect a retained result after the target is
Ending without issuing a target borrow.

## 6. Spatial and presentation values

- SceneComponent: configured/cached local placement; its technical Entity is
  owned except for @root, which borrows the owner's root (C04/C05/C10).
- StaticMeshComponent: PlayVisual pair, local visible flag, latest qualified
  PlayVisualStatus. Whole mesh/one material only; hiding preserves the selection.
- CameraComponent: vertical FOV radians, near/far with defaults 1.0/0.1/1000;
  finite 0 < FOV < pi and 0 < near < far. Active selection additionally requires
  valid invertible settled placement and a permitted scope.
- Active camera: qualified component ref or the explicit legacy owner/lens
  selection. Adding a camera does not select it. Invalid selection produces the
  existing empty-view result; no search for an arbitrary fallback.

RenderScene/RenderItem and native ViewpointDesc retain their technical values;
neither receives a component or Level pointer.

## 7. Prepared authored composition

Fields per Level object: existing local UUID/type/dataVersion/transform/data,
ordered component declarations (key/type/dataVersion/updateEnabled/data/optional
scene placement), resolved owner-local graph and optional main camera target.
Apply C01–C05, C10–C11, C15–C16.

The root is implicit. User declarations cannot name reserved keys. Duplicate
keys across source declarations and default OnCompose members reject; they do
not become implicit overrides. Native refs are constructed at runtime, not stored
in source.

All retained configs, descriptor arrays, parent indices and graph scratch reserve
through PlanDecodeContext including alignment/destructor bookkeeping. Owner and
component custom-data totals share the same 512-KiB Level allowance. Constructor
calls copy settings; plan-backed views expire at certified plan release.
Keep created-owner refs and source-order component ref associations in separately
charged mutable composition metadata. Host ComposeObject uses this mapping and
two-pass builder placement; immutable canonical settings remain unchanged.

## 8. Callback issuer and authority

Extend existing CallbackOrigin/issued access values with issuer kind
(game/owner/component), full component identity, owner identity and a private
record hint. Both captured origin and current outer origin must remain valid.

This closes the self-removal → owner/game getter → wider authority escape.
Nested Borrow.Use retains the outer issuer/epoch and only narrows authority.
No per-component arena slot, global current component, TLS or reference counting.

## 9. State and teardown transitions

Pending → Prepared → Ready → Ending → Retiring → reaped/Expired.
Failure may move Pending/Prepared/Ready directly to Ending. Hook attempts latch
before entry; only successful Start requires Stop, entered Prepare requires
Release. Removal fixes the first cause and freezes key reservation.

Dynamic cohorts are fixed before dispatch. Owner update precedes component
updates; created members wait for a later cohort. Owner/Level/session close
completes all required Stops before Releases; child-first component Release/root
last precedes owner Release. Root wrapper teardown never destroys the root Entity.

## 10. Aggregate accounting

Before creating the application, compute with checked arithmetic:

existing adapter/provider metadata + owner arrays + compact component arrays +
scene-operation storage + component indices/keys + tagged shared command storage.

Do not count an allocation twice or omit array/alignment/lookup bookkeeping.
Native root objects count toward the shared 8-MiB request limit; scene entities
count toward the existing 4-MiB transform capture budget. The application arena,
source plan pool, Asset scopes/demands and GPU claims keep their current ownership
and limits. C18 must be used consistently by arena/factory validation.

Actual aligned size reports from Windows and Android are required evidence before
the proposed defaults can be adopted.
