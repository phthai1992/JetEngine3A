# Authoring components

Scope: C++17 gameplay and Level-v3 authoring. Reviewed: 2026-11-08.
The [component contract](../Architecture/Contracts/components.md) defines exact
lifetime, cleanup, authority and limit rules. Use the existing Windows/Android
toolchains and run commands from the repository root.

## Start with a project-owned capability

[SandboxHealthComponent](../../Projects/Sandbox/Source/Sandbox/Private/SandboxComponents.h)
is reused by SandboxPlayer and SandboxDestructible. Its
[implementation](../../Projects/Sandbox/Source/Sandbox/Private/SandboxComponents.cpp)
copies maximum health in its constructor, validates 1..10000 in OnPrepare and
clamps damage. ContentValidation's
[ValidationLifetimeComponent](../../Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationComponents.h)
uses a different capability: finite 0<seconds<=60 and explicit updates followed
by RequestRemove. Neither project implements a component dispatcher.

For a new type, derive from PlayComponent or SceneComponent, declare its own
JET_OBJECT_BODY and define metadata in its cpp with JET_OBJECT_IMPL_NO_FACTORY
when constructor settings are required. RegisterComponent<T> in game OnConfigure;
register the owner classes separately with Register<T>. Add every authored cpp to
its owning source/test list in Scripts/Build/JetEngineModules.psd1; files are not
discovered automatically. Do not include a different module's Private headers.

Constructors only copy settings. Place lifecycle work in OnPrepare, OnStart,
OnUpdate, OnStop and OnRelease. Component updateEnabled defaults false and is
independent of the owner's update flag. Native destruction runs no author hooks.

## Compose defaults and add at runtime

An owner's OnCompose receives ComponentBuilder. The real Sandbox owners use:

```cpp
Core::RuntimeResult SandboxPlayer::OnCompose(GameFramework::ComponentBuilder& b) {
    GameFramework::ComponentSpawnDesc desc;
    desc.key = "health";
    return b.AddComponent<SandboxHealthComponent>(desc, 100).result;
}
```

This runs after the counted @root binds and before graph validation/Prepare.
Authored components precede OnCompose members. Keys must be unique across both
sources; use explicit owner settings to configure defaults instead of declaring
the same key again. The builder can resolve initial forward parents with
ReferenceByKey/SetScenePlacement, but cannot issue World/input/travel commands.

Inside a permitted Ready owner callback, ordinary Add returns Pending:

```cpp
// Inside the owner; backupHealth_ is a PlayComponentRef member.
GameFramework::ComponentSpawnDesc desc;
desc.key = "health_backup";
auto added = AddComponent<SandboxHealthComponent>(desc, 50);
if (!added) return added.result;
backupHealth_ = added.component;
return Core::RuntimeResult::Success();
```

In a later callback, reacquire a checked borrow and handle state explicitly:

```cpp
auto found = FindComponent<SandboxHealthComponent>(backupHealth_);
if (!found) return found.result;
if (found.state != GameFramework::PlayReferenceState::Ready)
    return Core::RuntimeResult::Success();
return found.borrow.Use([](SandboxHealthComponent& health) {
    health.ApplyDamage(10);
    return Core::RuntimeResult::Success();
});
```

Use only inside the current callback and retain no supplied C++ reference.
Pending/Ending/Expired have no borrow. FindComponentByKey<T> and bounded
FindComponents<T> are available; insufficient list capacity leaves the buffer
unchanged and reports the required count. FindOwner remains Ready-only during
initial component Start. Owner Start can coordinate with already-started initial
components before publication; owner Prepare cannot treat Prepared as Ready.

RequestRemoveComponent(ref), or RequestRemove on the component, immediately revokes
ordinary access. Cleanup runs after author stacks unwind; keys remain reserved
until certified reaping. Wait for Expired before reusing a key. Ref identity owns
nothing and never resolves a replacement. Reacquire World/Level/input/manager views
per invocation; keeping them cannot restore authority after self-removal.

## Scene, mesh and camera

Every PlayObject has reserved @root, sharing its existing placement. Other
SceneComponents own separate Entity placements. Use ScenePlacementDesc with an
explicit identity Transform and optional same-owner parent; empty parent means
@root. Behavior components accept no scene placement. Root replacement and
cross-owner/Level parenting are unsupported.

GetLocalTransform/GetWorldMatrix copy current values. AttachTo returns a queued
token; query its exact outcome later. KeepWorld uses settled apply-time poses and
rejects singular parents or shear without approximating geometry. One pending
operation is allowed; accepting the next operation evicts the previous terminal
result. Choose RejectChildren or explicit Cascade when removing a scene branch.

StaticMeshComponent takes StaticMeshSettings{visual, visible}. Select a whole
mesh and one material; material slots/sections are not supported. SetMesh and
SetMaterial require the opposite selection already exists; SetVisual sets both
atomically. GetVisualStatus is separate from gameplay Ready. Hidden selections
and all legacy/component visuals share the existing tuple limit. Owner visibility
does not rewrite local visibility/update flags.

CameraComponent takes CameraSettings{verticalFovRadians, nearPlane, farPlane}.
Require finite 0<FOV<pi and 0<near<far. Select a Ready camera explicitly with
GetWorld().SetCamera(ref). Adding one does not select it. Removing/unpublishing
the active camera yields an empty view until explicit selection; no fallback
camera is chosen. Existing root visual and PlayViewpoint APIs remain supported.

## Declare components in Level-v3

The runnable authored examples are
[Sandbox ComponentsEntry](../../Projects/Sandbox/Content/Levels/ComponentsEntry.jetlevel)
and [ContentValidation ComponentsEntry](../../Projects/ContentValidation/Content/Levels/ComponentsEntry.jetlevel).
Both are additional package roots; ordinary startup defaults remain unchanged.
They demonstrate real custom codecs, a forward scene parent and an explicit
owner/component camera target. Register runtime types and authored codecs
separately in the production application and pure content checker.

Level semantic version 3 uses [[objects.components]] with key, stable type,
dataVersion, optional updateEnabled/data/scene and a main viewpoint containing
object UUID plus component key. Built-ins are jet.scene, jet.mesh and jet.camera.
The saved camera must be explicitly declared; an opaque OnCompose-only camera
cannot satisfy pure preflight. Declare all component asset IDs in Level.dependencies.
Do not mix object.visual with explicit component declarations. Exact syntax and
normalization rules are in the [Level format](../../specs/014-playobject-components/contracts/level-format.md).

Create new content with WorldLevelTool new-level/create-starter --schema 3.
Without the flag the default stays schema 2. Old content is never rewritten by
load/cook. Follow the [guarded upgrade procedure](level-authoring-and-migration.md)
for migrate-level dry-run, isolated candidate validation, apply and recovery.

## Run the examples and checks

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox -Module GameFramework
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/component-cooker.ps1 -Platform Windows -OutputDirectory Saved/Validation/component-authoring-cooker
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Integration/component-production-windows.ps1 -OutputDirectory Saved/Validation/component-authoring-production
```

Use fresh ignored output directories for every attempt. The first command builds
both production consumers and executes the selected contracts; the cooker uses
isolated source copies, real project codecs and zero-constructor preflight.
The Debug production runner selects both projects' opt-in component scenarios:
100 cycles, four meshes/cameras, Level unload, actual host surface reload and
certified component/resource drain. Environment is restored after execution.
Release disables this opt-in observation path; it retains separate native coverage.

Android execution requires an explicitly selected serial, DeviceKind and ADB
server port on the validation/production runners. See the
[feature quickstart](../../specs/014-playobject-components/quickstart.md) for exact
commands. Host fixture tests and successful APK compilation do not prove device
execution; MuMu does not establish physical ARM64 observations.

Roots count toward 8192 components/World and 64/owner. Types and commands are
shared (128/4096); metadata, native requests and prepared configs retain their
aggregate limits. Query actual ContentStatistics and component diagnostics;
logical removal does not prove GPU completion. Failed/Deferred/Inconclusive
reports remain evidence with their original meaning.

For sectioned `JETMESH2` meshes, per-slot material overrides, `.jetmodel` source
assets, opt-in Level semantic schema 4 (`preparedModels` / `runtimeMaterials`),
and runtime `PlayLevel::CreateModel` composition, see the
[mesh and model authoring guide](mesh-and-model-authoring.md).
