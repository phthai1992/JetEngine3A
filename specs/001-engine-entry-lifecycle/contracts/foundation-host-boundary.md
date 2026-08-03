# Contract: Private Foundation Host Boundary

## Decision Required Before Implementation

This feature requires accepted ADR-0004, which explicitly supersedes ADR-0002's
single-path foundation include rule. ADR-0002 must record that it is superseded.
ADR-0004 must permit the exact private Launcher host path below in addition to
`ForgeBackend`, amend the constitution, and retain the prohibition on all public
leakage.

## Permitted Source Boundaries

| Area | May include foundation headers | Public contract rule |
|---|---|---|
| `Engine/Source/Runtime/ForgeBackend/Private/**` | Yes | No foundation type may appear in a public header. |
| `Engine/Source/Programs/Launcher/Private/FoundationHost/**` | Yes, only for `JetEngineApp` host adaptation. | No public header is created by this component. |
| All other Engine, Framework, Project, and test public headers | No | No foundation include, inheritance, pointer, reference, enum, descriptor, or callback type. |

## Boundary Conversion

| Host-owned input | Engine-owned value | Lifetime |
|---|---|---|
| Window settings and host window | `ApplicationLaunchDesc` / `RenderSurfaceDesc` | Value copied for initialization or one surface generation. |
| Host reload reason | `ReloadReason` | Value copied per load/unload callback. |
| Host input state | `InputSnapshot` | Borrowed by one `Tick` call only. |
| Native frame command/image | `FrameContext` and GraphicsRHI handles | Valid only through the current `RenderFrame` call. |
| Host error message | `RuntimeFailure` diagnostic | Owned by EngineRuntime for the session. |
| Automation command line | private `AutomationOptions` | Immutable configuration owned by JetEngineApp for one host run; never crosses into Runtime, Framework, or Sandbox. |
| Automation progress | private `AutomationRunState` | Owned by JetEngineApp across its `Exit -> Init` reset cycle; never crosses into Runtime, Framework, or Sandbox. |

## Entry Rules

- There is exactly one production application-main macro invocation in the Launcher private host.
- The class passed to the macro is `JetEngineApp` and must be safely default-constructible.
- The constructor may set host window defaults but must not initialize engine services; the host opens the window before calling `Init`.
- The host, not a game module, converts command-line input into the initial project selection/configuration.
- Automation controls are private host configuration. They may request a finite
  scripted run, capture/report, startup fault injection, or a post-present The Forge
  device-reset injection; they are not a public Engine or game API.
- The host records device-reset injection as consumed before requesting it. It must
  observe a post-reset frame before capture/final ordinary exit, preventing a second
  injection after The Forge re-enters `Init`/`Load`.
- The first feature target may select Sandbox by default. Dynamic project selection is a later feature.
- On a The Forge device reset, the host accepts the upstream full
  `Unload -> Exit -> Init -> Load` sequence. The next `Init` starts a new
  JetEngine session; normal resize does not.

## Enforcement

- A repository check rejects foundation header includes outside the permitted private paths.
- A repository check rejects foundation symbols from any JetEngine public header.
- A linker/build check proves exactly one process entry exists.
- Integration tests record the host-to-runtime lifecycle mapping and validate reload/shutdown ordering.
