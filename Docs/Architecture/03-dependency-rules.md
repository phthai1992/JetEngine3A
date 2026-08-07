# Dependency Rules

## Status

- Maturity: required rules
- Scope: all source modules
- Last reviewed: 2026-08-07

## Allowed direction

```text
Project
  -> Framework
      -> EngineRuntime and public Engine contracts
          -> Renderer / RenderCore / Asset / Application
              -> GraphicsRHI / Platform / Core
                  -> ForgeBackend
                      -> The Forge
```

This is a simplified ordering. A module may skip layers and use an approved lower-level public contract, but dependencies may never point upward.

## Hard rules

1. Direct foundation includes are allowed only at three canonical boundaries:
   `ForgeBackend/Private/**` for graphics translation,
   `Programs/Launcher/Private/FoundationHost/**` for private
   IApp/application-entry adaptation, and the exact file
   `Engine/Source/Runtime/Core/Public/Math.h`, which may include only
   `Common_3/Utilities/Math/MathTypes.h`.
2. The exact Core gateway exposes only `JetEngine::Math::Vec2`, `Vec3`, `Vec4`,
   `Quaternion`, `Mat3`, `Mat4`, `MatrixTransform`, and `Transform`. Public
   consumers must include `Math.h` and use those aliases; they may not expose raw
   or non-allowlisted upstream spellings even when transitively declared.
   Graphics, renderer, resource, command, swapchain, window, Android-native,
   application-host, and lifecycle types remain forbidden from general public
   contracts.
3. `Core` may not depend on another JetEngine runtime module. Its sole Forge
   dependency is the pinned header-only math capability through the exact
   gateway; it must not add wrapper storage, conversions, graphics, host,
   platform, Framework, or Project dependencies.
4. Engine modules may not depend on Framework.
5. Engine and Framework modules may not depend on a game project.
6. A game project may only consume public module headers.
7. Renderer consumes render-scene data; it does not traverse gameplay objects.
8. Framework components refer to graphics and assets through stable handles, not native pointers.
9. Programs may depend on Runtime; Runtime may not depend on Programs.
10. Tests may depend on the module under test and explicit test utilities, but production modules may not depend on tests.
11. `Tests/Architecture/verify-foundation-boundary.ps1` and the public-contract
    compile target are build gates; exactly one production entry must reside in
    `Launcher/Private/FoundationHost`.
12. `ANativeWindow`, `ANativeActivity`, `android_app`, and other Android native
    types follow the same rule as The Forge types: they may appear only inside
    approved private platform adaptation and must not enter a public contract.
13. The public ForgeBackend surface adapter uses engine-owned types
    (`IGraphicsDevice`, `RuntimeResult`, and an integer-sized borrowed value).
    Native conversion and lifetime state remain private to ForgeBackend.
14. JetEngine must not own an Android Java/Kotlin Activity or place game/runtime
    ownership in Java/JNI. Generated packaging copies the pinned upstream
    `ForgeBaseActivity` unchanged and launches the existing native `JetEngineApp`.
15. Android build metadata and tooling are opt-in under
    `Scripts/Build/Android/**`. Windows generation and build code must not import
    that manifest, probe Android/JDK/NDK/Gradle tools, or require their variables.
16. A test-only host (for example `Engine/Tests/HeadlessHost`) must drive a
    module through only its public contracts and must never link into a
    shipping target. `Tests/Architecture/verify-foundation-boundary.ps1`
    enforces this by reading the build manifests directly and failing if a
    shipping target's `Sources` reference a test-only host or its test
    doubles (for example `NullGraphicsDevice`).

## The Forge boundary

The physical submodule lives under `Engine/Foundation/TheForge` because it is foundational, but it is still external upstream source. Physical location does not grant other modules permission to depend on it.

```mermaid
flowchart LR
    PublicAPI["GraphicsRHI public contracts"] --> Adapter["ForgeBackend private translation"]
    Adapter --> Forge["The Forge API"]
    Host["Launcher private FoundationHost"] --> Forge
    Consumers["Engine / Framework / Projects / tests"] --> MathGateway["Core public Math.h"]
    MathGateway --> MathHeader["Pinned MathTypes.h"]
    Game["Framework and Projects"] --> PublicAPI
    Game -. forbidden .-> Forge
```

The math edge is an exact-file, exact-header, alias-only exception. Scanners must
canonicalize paths and reject every other include containing `TheForge`, any
`Common_3/**` path, or bare `MathTypes.h`. A directory-wide Core allowance must
not be inferred. The gateway's transitive declarations are not a supported
surface.

If The Forge lacks a capability, first decide whether the capability belongs in:

- a private `ForgeBackend` extension;
- an engine-owned public graphics contract;
- a high-level renderer feature;
- or an upstream contribution to The Forge.

Do not expose a Forge type simply to avoid writing a translation layer. The sole
exception is the approved type-identical math allowlist, where adding wrapper
storage or conversions is itself forbidden by ADR-0006.

FoundationHost may adapt the selected application lifecycle, including The Forge
device-reset and Android surface lifecycles, but it must not expose a host API or
a graphics API. A Windows device reset ends the current JetEngine runtime session
and lets The Forge recreate the window and invoke Init/Load for a new session;
normal resize preserves the existing session. Android `TERM_WINDOW` is different:
it unloads and clears only window-bound resources with `SurfaceRecreated`, then a
later `INIT_WINDOW` binds and loads a new surface while the same runtime session
and Sandbox World remain alive. Final `Exit()` is the Android session-shutdown
authority.

The Android integration edges are therefore exactly:

- `Launcher/Private/FoundationHost` to The Forge application callbacks and the
  public EngineRuntime/ForgeBackend adapters;
- `ForgeBackend/Private` to The Forge renderer and platform window conversion;
- generated packaging to the upstream Activity/scaffold as copied inputs.

There is no edge from Android or any non-math The Forge capability into Core,
Framework, Projects, or a public Runtime contract. The only foundation edge into
Core is the pinned math header through the exact public gateway.

## Data crossing layers

Preferred cross-layer data:

- immutable descriptors;
- stable identifiers and generation-checked handles;
- value types with explicit ownership;
- snapshots or command queues;
- narrow interfaces owned by the consuming layer.

GPU handles are opaque values whose native allocations are owned by the private
backend. `FrameContext` and its command list are borrowed only for one render
callback; submission/discard invalidates them.

Discouraged cross-layer data:

- mutable global state;
- backend pointers;
- gameplay object graphs passed to rendering;
- public headers that include an implementation dependency;
- callbacks whose lifetime is not documented.

## Handling an exception

A requested dependency that violates these rules requires an ADR. The ADR must explain:

1. why an existing boundary cannot satisfy the use case;
2. the direction and lifetime of the new dependency;
3. alternatives considered;
4. migration or removal strategy;
5. how the dependency will be tested automatically.
