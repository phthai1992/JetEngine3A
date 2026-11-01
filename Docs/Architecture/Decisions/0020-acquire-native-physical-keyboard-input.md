# 0020: Acquire Windows physical keys through an exclusive native registration

- Status: Accepted
- Date: 2026-10-31
- Decision owners: Launcher/FoundationHost and Windows input integration
- Supersedes: 0019 only for the ban on any new raw-input registration
- Superseded by: None

## Authority and evidence

This is an implementation refinement within the repository owner's accepted
NativeInputAdapter scope: `đồng ý hướng NativeInputAdapter, cập nhật ADR rồi
triển khai tiếp P1. Gỡ fork, trả The Forge về upstream và giữ lại các phần đã làm
không phụ thuộc fork.` No module, public API, lifecycle owner or upstream source
change is introduced. It corrects an overly restrictive API choice in0019;
that decision's body remains historical.

The initial real Windows trace showed W rewritten by the desktop input utility
into VK_PACKET/Unicode before the HWND subclass, with no physical Down. A
message-only producer therefore cannot meet the physical-control contract in
this environment. Text/IME output is not a physical-key signal.

## Decision

NativeInputAdapter registers ONLY keyboard usage page1/usage6 for the borrowed
host HWND with foreground flags0. The unchanged pinned Forge registers a mouse
collection on its own raw-input thread; that registration is not replaced.
Before acquisition, inspect GetRegisteredRawInputDevices and refuse to override
an existing keyboard registration. There is one owner per device collection.
Copy RAWKEYBOARD values from WM_INPUT synchronously with GetRawInputData and
always forward through DefSubclassProc for native cleanup and host handling.
Decode MakeCode plus E0 and break flags into the existing engine controls.
Ignore legacy keyboard messages to avoid double delivery; retain subclass
mouse/focus handling. No RIDEV_NOLEGACY, global keyboard hook, second event loop,
background keyboard sink, IME state mutation or input injection is introduced.

On teardown/window destruction remove only the registration still owned by
this HWND, using RIDEV_REMOVE and a null target, before callback storage expires.
Do not remove a newer owner's registration. Device-reset Init reacquires the
channel after the previous session detaches. Focus reconciliation and all
bounded/epoch/timestamp/neutral-baseline semantics of0014/0019 remain unchanged.

## Verification and alternatives

Test registration conflict refusal, legacy-message suppression, real OS raw
Down/Up on the running app, short mouse edges, focus release, detach and window
destruction; rerun the disconnected-translation control. Raw keyboard timestamps
remain unavailable; observation time is advertised. Android is unchanged.

Changing the user's global input utility, interpreting Unicode as physical
keys, polling edges, stealing another library's keyboard registration and
patching The Forge are rejected. A future upstream keyboard registration must
cause an explicit integration review rather than silently replacing its owner.

References: [registration ownership](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerrawinputdevices),
[RAWKEYBOARD fields](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-rawkeyboard).
