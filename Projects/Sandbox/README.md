# Sandbox

- Project type: Sandbox
- Status: implemented typed content and native input consumer; P1 final validation remains open
- Purpose: first real consumer used to validate public Engine and Framework contracts

The Sandbox must behave like an external game project. It must not include The Forge, use private module headers, or host reusable engine implementation.

Project.psd1 selects its factory and native cooked content from Scene.jetsrc.
World open requests scoped mesh/texture/material demands asynchronously; close
releases them. Production extraction emits194 drawables (192 grid items plus
the two depth witnesses). Declared common UnlitColor shaders and indexed geometry
replace built-in geometry. The same engine/Launcher sources build ContentValidation.

Input interpretation stays here. Keyboard movement is game-owned; mouse drag
and the first selected touch activation steer the viewpoint. Ordered events
preserve a complete drag between ticks even when final held/contact state is
empty. Contact cancellation, new activations and discontinuities do not create
a position jump. No-input frames perform no viewpoint write. Source-independent
steering tests and actual source/commitment/consumer scenarios are separate.

## Managed composition

`-CompositionProfile PlayObjects` selects CreateSandboxPlayApplication from
SandboxPlayApplication.h. Its application source creates a fresh SandboxPlayGame
per session. The default profile remains Legacy. Both use the existing Launcher.
See the [Framework walkthrough](../../Framework/Source/GameFramework/README.md).

SandboxPlayGame registers its own still, input and time types. It creates194
visuals and one invisible viewpoint. The first witness moves at0.35 units/second
for WASD; Space nudges up at0.12 units/second. Mouse drag and touch deltas move it in the XY plane. The second uses a
small horizontal time oscillation. The other192 visuals have updates disabled.
The ordinary manager creates a nonvisual probe, finds it through a checked
borrow, requests removal and observes expiry. A replacement also verifies that
its retained old World rejects access. No shared dispatch edits are needed.

```powershell
./Scripts/Build/Windows/GenerateJetEngineSolution.ps1 -CompositionProfile PlayObjects
# Build Build/Windows/PlayObjects/JetEngine.sln, target JetEngineSandbox.
./Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Project Sandbox -Configuration Debug -CompositionProfile PlayObjects
```

Windows binaries are under Binaries/Win64/PlayObjects/<configuration>.
Android APK/native artifacts use Binaries/Android/arm64-v8a/PlayObjects, separate
managed caches/staging and application ID com.jetengine.sandbox.playobjects
(plus .debug for Debug). Use run-validation.ps1 with the same profile/project
to create fresh receipts before managed production probes. SkipBuild requires
matching source, factory/header, generated selection, toolchain and artifacts.

<!-- module-contract-v1 -->
## Module ownership

Sandbox owns sample-specific viewpoint/input rules and selection of its cooked scene.

## Module contract

The owning [contract source](Source/Sandbox/Public/SandboxGameInstance.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Failed content/session startup propagates failure. Loading resources are not reported as rendered; closed World scopes reject new requests.

## Module compatibility

The project consumes the same engine as ContentValidation, selects assets by authored IDs and adds no project literals to generic Renderer/Launcher code. Authority: [accepted decision](../../Docs/Architecture/Decisions/0016-versioned-cooked-assets-and-async-residency.md).
