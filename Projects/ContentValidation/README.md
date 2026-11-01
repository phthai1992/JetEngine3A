# ContentValidation

An independently selected game consumer of the shared engine. Project.psd1
declares its factory, application identity and generated typed startup content.
Its authored Scene.jetsrc produces a quad, texture and material distinct from
Sandbox's triangle through the native AssetCooker. World open issues scoped
asynchronous demands; World close releases them and prevents late delivery.

The game creates132 drawable records plus one viewpoint. The renderer uses the
declared UnlitTextured recipe, indexed geometry, RGBA8 texture/sampler and two
independent uniform batches. CPU Ready and actual GPU Resident are separate.
Native content tests record complete submission, lifecycle and capped-profile
counters; visual acceptance requires inspecting the captured frame separately.

Generate the Windows solution with Scripts/Build/Windows/GenerateJetEngineSolution.ps1;
build JetEngineContentValidation in Debug, Release or Automation. Build Android
with Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Project ContentValidation
-Configuration Debug (or Release). Generated composition and cooked bytes stay
under ignored Intermediate, DerivedData and staged build outputs.

<!-- module-contract-v1 -->
## Module ownership

ContentValidation owns the independent textured/indexed consumer and its project-selected cooked inputs.

## Module contract

The owning [contract source](Source/ContentValidation/Public/ContentValidationGameInstance.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Content failure propagates through game/session startup; pending GPU resources are loading rather than silently replaced by built-in geometry.

## Module compatibility

It builds against the same generic engine sources as Sandbox and keeps project content/types outside Renderer, backend and generic Launcher implementation. Authority: [accepted decision](../../Docs/Architecture/Decisions/0016-versioned-cooked-assets-and-async-residency.md).
