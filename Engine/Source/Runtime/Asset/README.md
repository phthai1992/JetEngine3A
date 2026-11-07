# Asset

Scope: implemented module contract. Owner: Asset. Reviewed: 2026-11-07.

Asset remains Core-only. AssetId/key/digest differ from residency. Scope close
suppresses delivery while IO/captured preparation stays charged until acknowledgement.

Capture owns encoded bytes and copied validation/dependency metadata in charged native
pages; Prepare sees no live service/World pointer. Owner apply checks
domain/session/token, then rebases validated results. Fence before Drain/Shutdown;
sequential Pump remains compatible.

JETCOOK1 kinds 1-3 coexist with JETCOOK2 kinds 4/5. Generic envelopes/counts/DEPS are
validated here; semantic schemas/codecs remain above Asset. Counted catalogs are
borrowed immutable 64-file/two-shader views supplied by composition.

Detailed behavior: [maintained contract](../../../../Docs/Architecture/Contracts/assets-and-resources.md).

## Module ownership

Asset owns cooked validation, scoped CPU demand and privately captured preparation; workers perform no IO or gameplay callbacks.

## Module contract

The owning [contract source](Public/AssetSessionService.h) defines the callable surface and lifetime.

## Module errors

DataInvalid, IoFailure, Cancelled and CapacityExceeded are distinct. Owner-thread apply checks domain/token and suppresses a closed scope until cancellation acknowledgement.

## Module compatibility

Cooked schema v1 and AssetId/ContentKey encoding stay unchanged. Capture copies
bytes/metadata into charged native pages; every captured work must be fenced/applied
before service teardown. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0021-schedule-private-work-with-owner-thread-apply.md).
