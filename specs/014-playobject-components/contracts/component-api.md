# Component Authoring API Contract

Status: design for Feature 014, not current callable API. Public headers belong
to Framework/Source/GameFramework/Public; existing supported behavior remains
binding until ADR-0027 acceptance and implementation.

## 1. Public types and ownership

Planned headers: PlayComponentTypes.h, PlayComponentBorrow.h, PlayComponent.h,
SceneComponent.h, StaticMeshComponent.h, CameraComponent.h, ComponentBuilder.h.
Extend PlayObject.h, PlayTypeRegistry.h, PlayWorld.h and PlayTypes.h.

~~~cpp
enum class ComponentRemovalPolicy { RejectChildren, Cascade };
enum class SceneAttachmentRule { KeepLocal, KeepWorld };
enum class ComponentOperationState { Queued, Succeeded, Failed, Cancelled };

struct ScenePlacementDesc {
    PlayComponentRef parent{}; // invalid means owning root
    Math::Transform local = Math::Transform::identity();
};
struct ComponentSpawnDesc {
    std::string_view key;      // borrowed for Add; copied before return
    bool updateEnabled = false;
    std::optional<ScenePlacementDesc> scene;
};
struct ComponentOperationToken {
    PlayComponentRef component{};
    std::uint64_t sequence = 0;
};
~~~

PlayComponentRef is an inert value containing native ObjectId and qualified owner
PlayObjectRef. Its private record hint is only an optimization. Equality checks
identities, never hint/key alone. Object(), Owner(), IsValid() copy identity only;
they do not resolve it or keep it alive.

Create result: result + component ref. Inspect result: result + component ref +
PlayReferenceState. Find result: these fields plus a move-only
PlayComponentBorrow<T>. Non-result fields are usable only on success, except the
explicit required count of a CapacityExceeded list result.

ComponentDiagnosticStatus is copied inspection: component ref/key, process-lifetime
ClassInfo metadata reference, optional authored type key, last failure code/stage,
first ending cause and whether shared detail is retained. No instance pointer or
retained string view is returned. None/Success means no recorded failure.

## 2. PlayObject composition surface

~~~cpp
template<class T, class... Args>
PlayComponentCreateResult AddComponent(const ComponentSpawnDesc&, Args&&...);
PlayComponentInspectResult InspectComponent(PlayComponentRef) const;
template<class T> PlayComponentLookup<T> FindComponent(PlayComponentRef) const;
template<class T> PlayComponentLookup<T> FindComponentByKey(std::string_view) const;
template<class T>
PlayComponentListResult FindComponents(PlayComponentRef* out, std::size_t capacity) const;
PlayRequestResult RequestRemoveComponent(
    PlayComponentRef, ComponentRemovalPolicy = ComponentRemovalPolicy::RejectChildren);
PlayComponentRef GetRootComponent() const noexcept;
Core::RuntimeResult QueryComponentOperation(
    ComponentOperationToken, ComponentOperationStatus& out) const;
Core::RuntimeResult GetComponentDiagnostic(
    PlayComponentRef, ComponentDiagnosticStatus& out) const;
~~~

T must derive from PlayComponent, declare its own metadata and be registered.
Add uses the current synchronous initialized native factory/binder; it calls no
author lifecycle synchronously and returns a Pending ref.

FindByKey returns NotFound for a missing key. A missing/stale but well-formed exact
ref can be observed as Expired. Typed lookup checks the present native type
before issuing a borrow; malformed/foreign/wrong-owner or incompatible live type
returns InvalidArgument. Closed scope returns Cancelled.

Enumeration includes all non-reaped owned components, including @root and Ending
members, in creation order. It copies refs, not pointers or internal collections.
Insufficient capacity returns CapacityExceeded with required count, written=0 and
unchanged output; required is explicitly meaningful in this failure. A null
buffer is valid only with capacity zero. Reacquire the list after mutations.

QueryComponentOperation is copied inspection and needs no borrow of the target;
it can observe retained terminal outcomes for Ending/Retiring components while
the caller/owner scope remains valid. A removed issuer still cannot use this to
recover command authority. Reaped/evicted tokens return NotFound.

## 3. Default composition

~~~cpp
protected:
virtual Core::RuntimeResult OnCompose(ComponentBuilder&);
~~~

Builder AddComponent<T>(desc,args...) has the same validation/settings shape as
PlayObject Add. It only adds to the initial composition; Root() supplies the
reserved root ref for parent descriptions. Builder values expire on callback
return and cannot issue World/Level travel commands or activate a camera.

Builder ReferenceByKey(key,out ref) copies an already admitted same-owner initial
member ref without borrowing a Pending object. SetScenePlacement(ref,placement)
configures only a same-owner Pending spatial member's initial graph description;
it performs no native World mutation. Both operations share the limited Compose
epoch and reject reserved-root changes. They do not configure arbitrary user fields.

Authored members are admitted in authored order, then OnCompose additions in
builder order. The root precedes both. Duplicate keys reject; no override or
parent/key inference from display names.

Initial settings belong in constructor arguments/declared configuration.
Prepared components are not publicly Ready during owner OnPrepare. Use owner
OnStart to coordinate with its already-started components.

## 4. PlayComponent common surface

~~~cpp
PlayComponentRef Reference() const noexcept;
PlayObjectRef GetOwnerRef() const noexcept;
ComponentKey GetKey() const;             // fixed copied value, never a live view
template<class T> PlayLookup<T> FindOwner() const;
PlayComponentInspectResult InspectComponent(PlayComponentRef) const;
template<class T> PlayComponentLookup<T> FindComponent(PlayComponentRef) const;
template<class T> PlayComponentLookup<T> FindComponentByKey(std::string_view) const;
template<class T>
PlayComponentListResult FindComponents(PlayComponentRef* out, std::size_t capacity) const;
PlayWorld GetWorld() const noexcept;
PlayLevel GetLevel() const noexcept;
PlayLevelManager GetLevelManager() const noexcept;
PlayInputView Input() const noexcept;
Core::RuntimeResult SetUpdateEnabled(bool);
PlayRequestResult RequestRemove(
    ComponentRemovalPolicy = ComponentRemovalPolicy::RejectChildren);
PlayEndReason EndingReason() const noexcept;
~~~

FindOwner is ordinary Ready-only owner borrowing. It does not unlock a Pending
owner during initial component Start; the owner ref/settings/builder suffice
there. Constructor identity/getter authority is invalid.

The component-side Inspect/Find/list facade resolves only siblings owned by its
exact owner and retains the current component issuer. It does not borrow the
Pending owner. Therefore a later component OnStart can find an earlier-started
peer under the documented same-owner startup exception; foreign owners still
reject. The component currently entering Start is itself still Pending.

Every checked view must retain the effective component issuer, including when
obtained indirectly through owner or game getters. Self-removal invalidates both
new and saved command authority from that issuer. No raw owning pointer is
returned. Reference/key/ending snapshots do not confer command permissions.

## 5. Borrow and state matrix

~~~cpp
template<class Visitor>
Core::RuntimeResult PlayComponentBorrow<T>::Use(Visitor&& visitor) const;
~~~

Visitor returns RuntimeResult and runs inside the existing outer invocation,
with no wider candidate/cleanup ceiling. Retaining T& or using the borrow after
that invocation is unsupported/rejected; the borrow never extends native life.

| Situation | Result / state |
| --- | --- |
| Registered new component, not started | Success / Pending / no borrow |
| Started and eligible published scope | Success / Ready / borrow |
| Started before publication, owner OnStart or later same-owner component Start | Success / Ready / borrow under that exact ceiling |
| Prepared during owner OnPrepare; unrelated candidate observer | Success / Pending / no borrow |
| Ending/Retiring | Success / Ending / no ordinary borrow |
| Reaped exact ref while owner scope lives | Success / Expired / no borrow |
| Wrong live type, foreign or wrong owner | InvalidArgument |
| Closed binding or stale issuing authority | Cancelled |
| Forbidden stage | InvalidTransition |
| Wrong thread | ThreadViolation before mutable provider reads |

## 6. Registration

PlayTypeRegistry::RegisterComponent<T>() and its Host-only explicit ClassInfo
counterpart share the existing 128-type budget. Abstract base metadata is not a
constructible runtime type. Compatible duplicate registration is idempotent;
conflicting class/codec descriptors reject.

Runtime registration is sufficient for code-created components. Data-created
components also require ComponentTypeCodec; see [Level format](level-format.md).
No fields or serializers are added to ObjectRuntime::ClassInfo.

## 7. Built-in component API

SceneComponent:

~~~cpp
Core::RuntimeResult GetLocalTransform(Math::Transform& out) const;
Core::RuntimeResult SetLocalTransform(const Math::Transform&);
Core::RuntimeResult GetWorldMatrix(Math::Mat4& out) const;
Core::RuntimeResult GetParent(PlayComponentRef& out) const;
ComponentOperationResult AttachTo(PlayComponentRef, SceneAttachmentRule);
Core::RuntimeResult OperationStatus(ComponentOperationToken, ComponentOperationStatus& out) const;
bool IsRoot() const noexcept;
~~~

GetParent copies an invalid component ref for @root; other parent refs are
copied identities. Every rejected read leaves out unchanged. AttachTo behavior
and numerical rejection are in [spatial contract](scene-rendering.md).

StaticMeshComponent:

~~~cpp
Core::RuntimeResult GetVisual(PlayVisual& out) const;
Core::RuntimeResult SetVisual(PlayVisual);
Core::RuntimeResult SetMesh(Asset::AssetId);
Core::RuntimeResult SetMaterial(Asset::AssetId);
Core::RuntimeResult ClearVisual();
Core::RuntimeResult SetVisible(bool);
Core::RuntimeResult GetVisualStatus(PlayVisualStatus& out) const;
~~~

SetVisual validates and changes the pair atomically. SetMesh/SetMaterial are
convenience changes only when the other selection is already valid; otherwise
reject unchanged. There is no synthesized default material. Initialize an empty
visual through constructor settings or SetVisual. Empty pair means no visual;
one valid ID alone rejects. Material-slot overloads are outside this feature.

CameraComponent:

~~~cpp
Core::RuntimeResult GetPerspective(CameraSettings& out) const;
Core::RuntimeResult SetPerspective(const CameraSettings&);
Core::RuntimeResult PlayWorld::SetCamera(PlayComponentRef);
Core::RuntimeResult PlayWorld::ClearCamera();
~~~

CameraSettings holds verticalFovRadians=1, nearPlane=0.1, farPlane=1000 and
requires finite 0<FOV<pi, 0<near<far. Selection requires a compatible Ready camera
and ordinary World mutation authority. Public SetCamera/ClearCamera reject
candidate/cleanup ceilings; only the private main-startup selection bridge can
stage the authored default before publication. Adding/configuring never selects.
ClearCamera clears either component or legacy view selection explicitly.

## 8. Result and lifetime conventions

Existing copied PlayContentStatistics gains components, pendingComponents,
endingComponents, retiringComponents and componentCommands from actual component
state. ContentStatistics on the existing manager remains the observation surface;
its old resource fields keep their meanings.
components counts all non-reaped records including roots; pendingComponents is
Pending+Prepared, endingComponents is Ending, retiringComponents is Retiring.
componentCommands counts component work within the shared command queue, not an
additional queue allowance.

All mutation/checked read operations report RuntimeResult or a result structure;
no errors are silently converted to fallback content/identity matrices.
RequestRemove is Accepted/AlreadyEnding, not synchronous destruction.
AttachTo returns token + disposition and uses copied status for actual outcome.

Component lifecycle hooks and command ceilings are specified separately in
[lifecycle contract](lifecycle-access.md). Public layouts require a complete
same-source rebuild on both native graphs; no mixed-version ABI is promised.

## 9. Diagnostics without a larger Core recorder

Define failure stages None/Registration/Admission/Compose/Prepare/Start/Update/
Stop/Release/Access/Attachment/Visual. Keep only code/stage in compact per-member
state and at most the existing World first-failure/cleanup shared detail witnesses,
extended with component identity/key. Account their bytes; no per-component text ring.

GetComponentDiagnostic reads a non-reaped same-owner member without borrowing it,
including Ending; a reaped target returns NotFound and cannot acquire new authority.
Fields that cannot be safely identified are explicitly unavailable, not read
through a stale pointer. Wrong-thread errors return locally without writing a
mutable provider/sink.

Use existing RuntimeDiagnostic limits: stage <=31 UTF-8 bytes and message <=95.
Emit bounded correlated header/identity/key/type/detail parts with an explicit
part count/group; chunk long identifiers rather than overflowing a single record.
The group key is (nonreused ObjectRuntime registry domain, session-monotonic
failure serial), present on every part. World Bind/Unbind must not reset the
serial. A new session uses its new registry domain. Serial exhaustion emits no
reused key: preserve returned/copied failure, mark detailed observation lost and
report a critical loss indication.

Use at most 16 parts per retained error group, with payload chunks <=48 UTF-8
bytes and complete prefix <=47 bytes, so each message fits 95 bytes. Indices/count
must agree across the exact group key. Identical re-exported events may be
deduplicated by full native sequence/content; conflicting duplicate parts or
cross-domain/cross-serial mixing invalidate the observation.
Split valid UTF-8 on code-point boundaries within the byte cap; report invalid
input or detail loss explicitly rather than producing malformed exported text.
Missing parts, truncation or retention/export loss invalidate the affected
observation interval. Do not enlarge Core buffers or infer complete diagnostics
from the probe's own loop counters.

Add default-compatible IGameDiagnosticSink::RecordCritical(stage,message), whose
default calls Record; the EngineRuntime implementation overrides it to force
Critical retention for component failures/required witness groups. This preserves
old sink implementations and existing ring capacities, including Release sampling
semantics. Returned failure and copied status remain observable even if detailed
retention is unavailable. Tests must distinguish rejection from diagnostic loss.
