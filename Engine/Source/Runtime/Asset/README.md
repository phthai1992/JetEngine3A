# Asset

Asset owns UUID identities, SHA256 content keys, the checked scalar cooked wire
format v1, byte-source tickets and the session-owned CPU request/cache service.
It depends only on Core. Host filesystem access is injected; no World, Forge,
GraphicsRHI, importer or shader compiler enters this module.

`AssetSessionService` starts before game OnInit. Session and World scopes issue
bounded demands through borrowed `AssetAccess`; closing a scope stops delivery
before game close callbacks. Pump validates full bounds, digest and dependencies
before publishing CPU Ready. Ready does not mean GPU Resident. A cancellation
retains its ticket and reservations until acknowledgement. A new scope requesting
the same asset waits for that acknowledgement before restarting the IO.

Scope/demand identities carry a nonreused owner domain and checked generations.
The owner thread controls admission, Pump and teardown. Shutdown cancels/drains;
failed acknowledgement retains ownership and cannot certify successful teardown.
The fixed registry/cache and alignment-rounded page reservations account CPU
storage before allocation. Admission exhaustion returns EO1 CapacityExceeded;
malformed payloads return DataInvalid. Closed/foreign scope access fails.

Generated ProjectContentDesc supplies selected cooked records and versioned
shader recipes. RenderCore resolves the material shader key through its open
scope and checks layout key/version and variant before creating GPU resources.
The host owns descriptor storage for the whole session. Payload views are
borrowed only while the demand and scope remain valid.

ProjectContentLoader remains a tested predecessor interface. Production projects
use asynchronous demands. Its blocking loading behavior is not the production
runtime path. Test fixtures remain separate from the native production cooker.

See specs/010-architecture-remediation/contracts/cooked-format-v1.md and
asset-session-lifecycle.md, ADR0016 and p1-resource-budgets.md. Native format,
service, delayed completion and Runtime integration tests run on both compilers.
## T090 private sequential preparation

Pump prepares admitted immutable cooked bytes into a temporary validated view,
checks the bounded dependency table, then applies Node.view/Ready on the owner
thread only. Existing byte/request/CPU caps still bound work. No worker dispatch
or public threading change is introduced. Existing corruption, cancellation,
expiry and wrong-thread tests exercise this production path on both platforms.
ADR0021 remains Proposed.

<!-- module-contract-v1 -->
## Module ownership

Asset owns cooked validation, scoped CPU demand and privately captured preparation; workers perform no IO or gameplay callbacks.

## Module contract

The owning [contract source](Public/AssetSessionService.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

DataInvalid, IoFailure, Cancelled and CapacityExceeded are distinct. Owner-thread apply checks domain/token and suppresses a closed scope until cancellation acknowledgement.

## Module compatibility

Cooked schema v1 and AssetId/ContentKey encoding stay unchanged. Capture copies bytes/metadata into charged native pages; every captured work must be fenced/applied before service teardown. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0021-schedule-private-work-with-owner-thread-apply.md).

## Captured preparation (ADR0021)

Pump(true) stages complete IO for CapturePreparation. Captured encoded bytes and
copied descriptor/validation/texture-dependency metadata live in one native-page
reservation charged to the existing CPU pool, including preparation metadata.
The worker sees private bytes and narrow cancellation/completion cells, never a
service/World/game pointer. Prepare validates into a private view; ApplyPreparation
checks owner thread, service domain, session and nonreused preparation token.
Only then is the result rebased to the original service-owned bytes and published.

A closing scope retains original/captured reservations until preparation acknowledges
cancellation. A new scope sharing that asset waits for the old result to be discarded
before fresh preparation. Every capture must be fenced and applied before Drain/
Shutdown; destroying an owner with unacknowledged work fails closed. Pump() without
arguments remains the sequential source-compatible path. Tight snapshot admission
can fall back to it without bypassing the CPU cap. Validation chunks remain bounded
by the admitted payload limit; no fixed CPU deadline is promised.

## Feature012 counted catalogs and cooked envelopes

ProjectContentDesc exposes immutable bounded file/shader views (64/2) borrowed
from the composition root until every session drains. Existing three-file
initializers remain an explicit mesh/texture/material compatibility bridge.
Service initialization validates counts/pointers before copying metadata; the
blocking typed loader traverses counts and resolves material/texture identity
without relying on file index. Source schemas and gameplay codecs are not here.

JETCOOK1 kinds 1–3 retain their byte/read semantics. JETCOOK2 WorldDocument=4 and
LevelDocument=5 use the exact 96-byte header, contiguous DVAL/DEPS chunks, ordered
nonzero direct dependency records and bounded canonical UTF-8/scalar value tree.
The validator checks digest, limits, arithmetic, depth, finite numbers and ordering
before publishing a view, preserving output on rejection. Session/worker paths
validate dependency ID/key/kind against immutable catalog snapshots captured by
value. Semantic fields, exact document dependency recomputation and codecs remain
SceneFramework work. No source parser, filesystem or Framework dependency enters
Asset.
