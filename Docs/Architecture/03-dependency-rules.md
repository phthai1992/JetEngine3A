# Dependency Rules

## Status

- Maturity: required rules
- Scope: all source modules
- Last reviewed: 2026-08-02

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

1. Only `ForgeBackend/Private/**` and
   `Programs/Launcher/Private/FoundationHost/**` may include The Forge headers
   directly. FoundationHost is limited to private IApp/application-entry adaptation;
   ForgeBackend remains the only graphics translator.
2. The Forge types may not appear in any JetEngine public header.
3. `Core` may not depend on another JetEngine runtime module.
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

## The Forge boundary

The physical submodule lives under `Engine/Foundation/TheForge` because it is foundational, but it is still external upstream source. Physical location does not grant other modules permission to depend on it.

```mermaid
flowchart LR
    PublicAPI["GraphicsRHI public contracts"] --> Adapter["ForgeBackend private translation"]
    Adapter --> Forge["The Forge API"]
    Host["Launcher private FoundationHost"] --> Forge
    Game["Framework and Projects"] --> PublicAPI
    Game -. forbidden .-> Forge
```

If The Forge lacks a capability, first decide whether the capability belongs in:

- a private `ForgeBackend` extension;
- an engine-owned public graphics contract;
- a high-level renderer feature;
- or an upstream contribution to The Forge.

Do not expose a Forge type simply to avoid writing a translation layer.

FoundationHost may adapt the selected application lifecycle, including The Forge
device-reset lifecycle, but it must not expose a host API or a graphics API. A
device reset ends the current JetEngine runtime session and lets The Forge recreate
the window and invoke Init/Load for a new session; normal resize preserves the
existing session.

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
