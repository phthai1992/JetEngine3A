# 0019: Use private native input adapters with an unchanged upstream host

- Status: Accepted
- Date: 2026-10-31
- Decision owners: Repository owner, Launcher/FoundationHost, Application, EngineRuntime, Windows/Android integration and validation owners
- Supersedes: 0014 only for input acquisition and its maintained-foundation gate; 0004/0005 only for the Android entry macro restriction
- Superseded by: 0020 only for the exclusive physical keyboard registration refinement

## Acceptance

The repository owner accepted the reviewed NativeInputAdapter direction for all
affected scopes on 2026-10-31: `đồng ý hướng NativeInputAdapter, cập nhật ADR rồi
triển khai tiếp P1. Gỡ fork, trả The Forge về upstream và giữ lại các phần đã làm
không phụ thuộc fork.` This records approval before implementation. Device and
build acceptance remain separate obligations. The requester also explicitly
selected MuMu instead of a physical Android device; evidence must identify its
ABI translation and may not describe it as physical ARM64.

## Context and alternatives

The original upstream revision 7443530ef7e888771f307de74b7872becfd64450 and the
verified upstream HEAD cd5046893faba2dc7869243873bf01f02a6f0df9 expose polling,
not an ordered contact/event stream, in public IInput.h. Private touch callbacks
are not an integration API. setCustomMessageProcessor is declared but is not
called by these Windows/Android event producers. A local foundation extension
was prototyped, but the owner rejects maintaining a fork. Polling cannot recover
short transitions or independent Cancel/contact lifetimes. Replacing the entire
native window/loop host now would expand P1 without improving input semantics.

## Decision

Keep The Forge **unmodified** at upstream revision
7443530ef7e888771f307de74b7872becfd64450 for host, window, loop and graphics.
No source bundle, local foundation branch or additional restore mechanism is a
production dependency. Acquire input through a JetEngine-owned
NativeInputAdapter inside Launcher/Private/FoundationHost. This is private L4
platform adaptation, not a new Runtime service or a Core responsibility.

Windows attaches SetWindowSubclass on the window's owner thread, copies Win32
keyboard/mouse messages and always forwards through DefSubclassProc. It does
not register another raw-input target. Restore/remove the subclass before
callback storage expires, including native window destruction. Focus regain
reconciles current keys and client pointer position through Win32; adoption
does not synthesize presses. Do not claim Win32 source timestamp precision:
record monotonic observation time separately.

Android uses a thin native android_main entry to retain the public
android_app pointer and delegates immediately through the public
RUN_APPLICATION_MAIN macro. The Forge still initializes and drives native-app
glue, callbacks, window and IApp. During IApp::Init, chain the public
android_app::onInputEvent and onAppCmd callbacks. Copy transient event data
synchronously, then call the saved callback exactly once with its original
arguments and preserve its handled result. Do not replace userData, consume
AInputQueue independently, finish/pre-dispatch events, or own an Activity/JNI
runtime. There is one native queue consumer. Detach before IApp::Exit storage
teardown and reattach after reset initialization. No ANativeActivity.instance
cast and no private Forge headers are permitted.

Android cannot query a complete reconciled held/contact baseline; advertise
that absence and remain neutral after interruption until new observed Down
transitions. Source timestamps are native monotonic event times; observation
timestamps use the host monotonic clock. Native pointer IDs never escape the
adapter: each activation receives an engine-issued key. Historical motion
samples preserve order without coalescing across transitions.

Both adapters are owner-thread-only, with fixed initialized storage for 256
events and ten contacts. The eleventh contact, event overflow, invalid ordering,
timestamp regression or counter exhaustion invalidates the incomplete stream.
The normalizer's existing epoch cancellation rules apply; fail closed before
identifier reuse. Rebaseline on focus/background/surface changes, drain during
non-rendering ticks, and close before Runtime destruction. Never tick gameplay
from a native callback. No callback invokes game or Runtime directly.

Application's engine-owned values, pure normalization, immutable Runtime
commitment and game interpretation remain governed by 0014. Native/Forge types
remain private. Existing Constitution II include boundaries do not expand:
the adapter uses native SDK interfaces inside the existing private host, and
the thin entry uses the already permitted public IApp application-entry macro.
The native acquisition responsibility supersedes 0014's explicit prohibition;
all unrelated host/graphics/cooked-byte containment remains binding.

## Migration and verification

Retain source-independent input DTOs, assembler, commitment, Sandbox consumers,
tests and unrelated P1 work. Replace ForgeInputSource and its native trace
payload; remove fork revision metadata, bundle restoration and fork-only tests.
Restore both platform manifests and the submodule to the exact upstream pin.
Do not rewrite prior experimental results as no-fork passes.

Run boundary/entry and dependency fixtures, common input tests with ten/eleven
contacts, both compiler graphs and actual Windows/MuMu production traces with a
disconnected-translation control. Verify callback chaining, teardown/reset,
focus key-up, short edges, contact reorder/lift/Cancel, background/resume and
surface generation. Full P1 remains open until its content/GPU/device gates pass.

Rollback removes adapter subscriptions before storage destruction and restores
a buildable coherent producer/consumer version. The rejected foundation fork
must not return as an implicit fallback. A future platform host migration needs
its own decision; this change does not authorize one.

## References

- [Win32 subclass lifetime](https://learn.microsoft.com/en-us/windows/win32/controls/subclassing-overview)
- [Public native-app glue contract](https://android.googlesource.com/platform/ndk/+/master/sources/android/native_app_glue/android_native_app_glue.h)
- [Single native queue consumer](https://android.googlesource.com/platform/ndk/+/master/sources/android/native_app_glue/android_native_app_glue.c)
- [Public Forge entry macros](https://github.com/ConfettiFX/The-Forge/blob/7443530ef7e888771f307de74b7872becfd64450/Common_3/Application/Interfaces/IApp.h)
