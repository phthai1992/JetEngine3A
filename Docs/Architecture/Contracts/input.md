# Input contract

Scope: native acquisition through committed frame values. Owner: Launcher/Application/EngineRuntime.
Reviewed: 2026-11-07. Authority: ADR-0014, 0019 and 0020 in the [index](../Decisions/README.md).

Launcher Private/FoundationHost owns the native owner-thread adapter. Windows
subclasses the borrowed host window and acquires physical raw keyboard input
exclusively without replacing another collection owner. Android composes public
native-app-glue callbacks and delegates entry through public RUN_APPLICATION_MAIN.
The Forge still owns the window, outer loop and queue consumption. Detach native
callbacks before session teardown; no native handles/key IDs enter public contracts.

[InputEvents](../../../Engine/Source/Runtime/Application/Public/InputEvents.h)
contains bounded ordered engine-owned events and contact lifetimes. Preserve
event order, device/contact identity and interruption semantics. Queue overflow
and interrupted focus/surface state must not leave stuck held contacts. Do not
reinstate the retired IInput polling/revision dependency.

EngineRuntime folds events and copies one
[InputSnapshot](../../../Engine/Source/Runtime/Application/Public/InputSnapshot.h)
at Input phase. All consumers in that Tick see the same committed value; host
changes afterward are invisible. Before first commit the snapshot is empty.
Legacy references are frame-bound session borrows; managed Input views expire
with their enclosing invocation. Copied snapshots retain data, not authority.

An unload interruption can drive a full zero-delta Tick before teardown so release
edges reach gameplay. Focus loss also publishes interruption samples under host
scheduling. Tick count, rather than Draw or OS callback count, defines a frame.
Button-to-action mapping and gesture/viewpoint meaning belong to each project.

Native compilation and synthetic injection establish only their observed scope.
Physical keyboard/device and OS-native window-loss obligations remain explicit in
the [history register](../../../specs/README.md) and [validation guide](../../Validation/README.md).
