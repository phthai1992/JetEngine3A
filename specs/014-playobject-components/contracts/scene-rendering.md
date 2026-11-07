# Scene, Mesh and Camera Contract

## 1. Technical spatial storage

GameFramework scene components reference World entities through private bindings.
Root wraps the owner's Entity; each ordinary scene member owns a distinct Entity.
Behavior components allocate no Entity. Keep existing EntityId layout and old
SetParent/ClearParent behavior.

Add an engine-owned checked reparent operation in World, implemented by planned
World/Private/PlacementReparent.h/.cpp. GameFramework queues component operations;
World applies a synchronous owner-thread technical change and knows no component
type or gameplay owner.

## 2. Atomic reparenting

At apply time validate the full component/parent identities, owner/Level, root
restriction, no cycle and no Ending/pending-destroy participants. The existing
EngineRuntime PrepareWorld fences its local capture before returning; normal
managed callback boundaries therefore have no outstanding capture. The new
checked operation rejects an unexpected outstanding capture with InvalidTransition,
then settles owner-thread placement before reading KeepWorld matrices. Framework
does not access a private runtime executor or invent a new worker/fence seat.
Failure preserves logical parent/local placement; prior settlement may refresh
the existing derived cache without changing that placement.

KeepLocal preserves the local TRS. KeepWorld computes
inverse(newParentWorld) * childWorld using settled apply-time placement.
Do not use a stale call-time pose or silently approximate shear.

Numerical checks:

- Finite affine values; binary64 inverse and linear rcond > 2^-17, excluding
  translation from conditioning.
- Compute column lengths in binary64; classify an axis missing only when its
  computed length is exactly zero. Do not replace tiny nonzero axes with zero
  by an epsilon rule. Normalize only nonzero columns, then test their pair dot
  magnitudes <= 2^-16. Complete missing axes afterward without division by zero;
  if all are zero choose identity rotation and zero scale.
- Reconstruct local and final world matrices; each corresponding element must
  satisfy abs(actual-expected) <= 2^-16 * max(1,abs(actual),abs(expected)).
  Check linear and translation elements independently.
- Choose reflection sign on the largest-length scale axis, ties X then Y then Z.
  Complete zero-scale missing axes with a deterministic orthonormal basis;
  choose least-aligned coordinate basis with X/Y/Z tie order.
- Normalize quaternion and canonicalize sign (nonnegative w, then first nonzero
  x/y/z when w is zero).

Non-invertible/ill-conditioned parents and non-TRS-representable results reject
with InvalidArgument, unchanged placement/parent. Stale/closing participants
cancel. Allocation/capture reservation failure returns CapacityExceeded before
mutation. Use approved Math aliases/scalar operations only; no upstream
decompose free-function include or silent skew loss.

## 3. Topology request outcomes

One pending operation per scene component. Acceptance returns a generation-
qualified token; Query returns Queued then Succeeded/Failed/Cancelled and code.
A conflicting second pending operation rejects unchanged. No hidden retry.

Terminal result is retained until the next operation is accepted or component
reaping; old/evicted tokens return NotFound and cannot resolve replacement IDs.
Request removal cancels still-pending topology work; its copied terminal status
can be inspected through the live owner's QueryComponentOperation while retained,
without borrowing the Ending component or granting ordinary mutation access.

## 4. Mesh extraction

StaticMeshComponent holds current PlayVisual and local visibility independently
of its parent/root. Effective drawable = owner visible AND local visible AND
published/open/visible Level. Parent mesh visibility does not overwrite child
flags or deactivate child camera selection.

On hide, retain selected asset IDs; World SetDrawable(false) clears technical
content, so restore SetRenderContent before setting drawable true again.
Include every mesh component plus legacy root visuals in the same 64-tuple
admission scan; count shared tuples once, never per-component Asset scopes.

Extract each mesh Entity using existing World extraction into RenderScene.
Renderer/RHI/ForgeBackend retain their interfaces and never see components.
Existing content observations qualify mesh visual readiness by scope/device/
surface/pipeline. A gameplay Ready component is not proof of GPU readiness.

V1 is whole mesh + one material. Do not synthesize missing materials, claim slot
support or alter shader/layout/payload formats. ClearVisual removes selection.

## 5. Camera and compatibility

CameraComponent stores checked perspective settings and uses its settled Entity.
PlayWorld SetCamera explicitly selects a compatible Ready camera under ordinary
World mutation authority. Public SetCamera/ClearCamera reject candidate/cleanup
ceilings, preserving existing global-operation restrictions. Only private Host
main startup selection is staged for publication; additive candidates cannot
change survivor view. Adding a camera does nothing to the active view.

Translate active camera to the existing native ViewpointDesc(EntityId,lens).
If the selected member is Ending/unpublished/invalid, clear it and use the
existing empty render scene; no random fallback, stale frame or identity view.
Surface recreation preserves component identity while presentation readiness
rebuilds.

Legacy owner/lens viewpoint and root visual stay supported as separate explicit
compatibility lanes. SetVisual/ClearVisual/GetVisualStatus on PlayObject affect
only that lane. Selecting either view kind replaces the other, without double
rendering or multiple active view ambiguity.

## 6. Startup selection bridge

Add a Host StartupViewSelection value with kind None/LegacyOwner/ComponentKey,
copied owner ref/key or legacy PlayViewpoint. Introduce
IPlayLevelContentSession::PopulateWithViewSelection(slot,level,out), whose default
delegates to existing Populate and converts its legacy result.

SceneFramework v3 resolves owner UUID to a Pending owner ref and retains camera
key during Populate. After complete component Start, the private adapter resolves
the key/type under candidate scope and stages selection. Do not require public
Pending lookup to return a mutable camera early. Existing providers/old main
selection keep the default method behavior.
