# Application

Scope: implemented module contract. Owner: Application. Reviewed: 2026-11-07.

Application is a header-only value-contract module: FrameTime, launch/reload values,
ordered input events and committed snapshots. It owns no OS loop, native queue, window,
World or action mapping. Copying input preserves values without lifetime or authority;
consumers obey frame/invocation borrowing.

Detailed behavior: [maintained contract](../../../../Docs/Architecture/Contracts/input.md).

## Module ownership

Application owns value-only time and normalized input contracts; platform acquisition and game mapping are separate owners.

## Module contract

The owning [contract source](Public/InputSnapshot.h) defines the callable surface and lifetime.

## Module errors

These value types do not perform IO. Producers expose overflow/discontinuity; EngineRuntime rejects unusable time before changing committed state.

## Module compatibility

No native window, key or contact identifier enters these values. Ordered edges, epochs
and contact baselines keep their accepted meaning. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0014-normalize-input-events-for-pc-and-android.md).
