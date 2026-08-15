# Contract: Render Scene Boundary

**Feature**: 006-render-scene-boundary
**Authority**: [ADR-0009](../../../Docs/Architecture/Decisions/0009-render-scene-boundary.md)

Public surface added or changed by this feature. Constitution principle V
requires every entry to state who owns each object, whether a reference is
owned, borrowed, or copied, and when it becomes invalid — so each does.

## RenderCore — `Public/RenderScene.h`

```cpp
namespace JetEngine::RenderCore {

// The frame's viewpoint, as matrices only. Which entity supplied it, and the
// field of view that shaped it, are game-side facts that never cross here.
struct RenderView final {
    Math::Mat4 view       = Math::Mat4::identity();
    Math::Mat4 projection = Math::Mat4::identity();
};

// One thing to draw. objectId is opaque: it orders and names the item for
// diagnostics and must never be resolved back against a World.
struct RenderItem final {
    std::uint64_t objectId = 0;
    Math::Mat4    world    = Math::Mat4::identity();
};

// Immutable per-frame snapshot. Owned by EngineRuntime for the whole session and
// refilled every frame. Valid from the start of the Extract phase until the end
// of the Render phase of the same frame; reading it outside that window is a
// contract violation. It holds no pointer, no EntityId, and nothing requiring a
// World to interpret -- that rule is what lets Render move to another thread
// later without a contract change.
struct RenderScene final {
    RenderView              view{};
    std::vector<RenderItem> items{};
};

inline constexpr std::size_t kMaxItems = 128;

} // namespace JetEngine::RenderCore
```

## RenderCore — `Public/RenderSceneBuilder.h`

```cpp
// The only writer of a RenderScene. Constructed on the stack for one Extract
// phase over a scene it does not own; the reference must outlive it, which the
// engine guarantees by constructing it inside the phase. Never stored, never
// returned, never copied.
class RenderSceneBuilder final {
public:
    explicit RenderSceneBuilder(RenderScene& target) noexcept;

    RenderSceneBuilder(const RenderSceneBuilder&) = delete;
    RenderSceneBuilder& operator=(const RenderSceneBuilder&) = delete;

    // Clears items without releasing capacity and resets the view to identity.
    // Called by the engine before the game is asked; a game never calls it.
    void Begin() noexcept;

    // Last call wins. A frame in which this is never called draws nothing,
    // which is the correct outcome when a viewpoint cannot be resolved.
    void SetView(const RenderView& view) noexcept;

    // Appends a copy. Returns false once kMaxItems is reached; the excess is
    // dropped and counted rather than truncated silently. Never throws and
    // never fails the frame.
    bool AddItem(std::uint64_t objectId, const Math::Mat4& world);

    [[nodiscard]] std::size_t ItemCount() const noexcept;
    [[nodiscard]] std::size_t DroppedCount() const noexcept;
};
```

## RenderCore — `Public/ViewMatrices.h`

```cpp
// Affine inverse of a viewpoint's world placement. Correct under non-uniform
// scale; a transpose-based inverse is not, and the difference is invisible
// until something is scaled.
[[nodiscard]] Math::Mat4 MakeViewFromWorld(const Math::Mat4& viewpointWorld);

// Left-handed perspective, no reverse-Z: JetEngine has no depth buffer yet.
// Converts to the foundation's horizontal-field-of-view and inverse-aspect
// parameters internally (research R1), so callers state the conventional form.
// Returns identity -- a visible failure rather than an undefined image -- for a
// non-finite or non-positive field of view, a non-finite or non-positive
// aspect ratio, or a near plane at or beyond the far plane. Non-finite
// matters: a zero-height extent divides to an infinite aspect and a zero-size
// extent to NaN, and neither is caught by a non-positive check alone.
[[nodiscard]] Math::Mat4 MakePerspective(float verticalFovRadians, float aspectRatio,
                                         float nearPlane, float farPlane);
```

## World — `Public/World.h`

The simulation container performs the extraction, calling **down** into the
render service. This is the World Runtime layer pushing into an engine service,
the same direction Unreal's `UPrimitiveComponent` pushes into `FScene`
(see [09-runtime-layers.md](../../../Docs/Architecture/09-runtime-layers.md)).

```cpp
// The second built-in record, alongside the transform. Not a component system:
// ADR-0008's two-consumer condition still governs that question.
// Rejects an invalid, destroyed, or foreign identity without mutating storage.
bool SetDrawable(EntityId id, bool drawable);
[[nodiscard]] bool IsDrawable(EntityId id) const noexcept;

// Appends one item per alive drawable entity, in slot order, carrying that
// entity's cached world placement. `const`: this reads World and writes only
// the builder, which is what makes the Extract phase's read-only rule a
// property of the type rather than a promise in a document.
//
// Stops appending once the builder reports its cap; the builder counts the
// remainder. Entities not alive at this moment contribute nothing -- destruction
// has already been applied for this frame when this runs.
//
// World names no view, no camera, and no viewpoint: it fills items only. The
// header forward-declares the builder, so no RenderCore header enters a World
// public include.
void ExtractRenderScene(RenderCore::RenderSceneBuilder& builder) const;
```

`World`'s opaque item identifier is produced internally from the entity's index
and generation. It is one-way by contract: nothing may resolve an item back to
an `EntityId`, because that is exactly what the value-snapshot rule forbids.

## EngineRuntime — `Public/IGameInstance.h`

Which entity the world is seen through is a **game rule**, so it is reported
from above the simulation. This is the whole of the game's involvement in
rendering.

```cpp
// Reported once per frame during the Extract phase. An invalid entity means
// nothing is drawn this frame -- a defined outcome, not a failure.
struct ViewpointDesc final {
    World::EntityId entity{};
    float verticalFovRadians = 1.0F;
    float nearPlane          = 0.1F;
    float farPlane           = 1000.0F;
};

// The default reports an invalid entity, so a game that draws nothing and a
// headless host both remain valid. Exposes no matrix, no render extent, no
// builder, and no graphics device, frame, command list, or presentation-surface
// type. When Framework gains its object layer, this is what a camera component
// answers -- the seam does not move.
[[nodiscard]] virtual ViewpointDesc CurrentViewpoint() const { return {}; }
```

`EngineRuntime` resolves that report into a `RenderView` — the affine inverse of
the viewpoint entity's world placement, and a projection built from the reported
field of view with the aspect ratio taken from the current render extent — then
asks `World` to append its items. The runtime decides *when*; it neither
simulates nor draws.

## GraphicsRHI — four narrow additions

```cpp
// GraphicsTypes.h
enum class BufferUsage : std::uint8_t {
    Vertex,
    Uniform,   // NEW
};

// IGraphicsDevice.h
// Replaces the whole contents of a buffer created with MemoryUsage::CpuToGpu.
// `data` is borrowed for this call and copied before it returns. Rejects a size
// that does not match the buffer's declared byte size, and a buffer that was
// not created for CPU writes.
virtual Core::RuntimeResult UpdateBuffer(BufferHandle buffer, const void* data,
                                         std::size_t byteSize) = 0;

// ICommandList.h
// Binds the buffer holding this frame's scene constants. Borrowed: the buffer
// stays owned by its creator and must outlive the frame. Named for what it is
// to the engine; the backend's descriptor-set machinery stays private.
virtual void BindConstantBuffer(BufferHandle buffer) = 0;

// Instance count added. instanceCount == 0 records nothing. The defaults are
// part of the interface and are bound statically at the ICommandList call
// site; implementations must not redeclare them with different values.
virtual void Draw(std::uint32_t vertexCount, std::uint32_t firstVertex = 0,
                  std::uint32_t instanceCount = 1) = 0;
```

No descriptor, root-signature, or shader-resource-table type enters the public
contract. `ForgeBackend` maps `BindConstantBuffer` onto its per-frame descriptor
set privately, which is what Constitution principle II requires of it.

## Renderer — `Public/SceneRenderer.h`

```cpp
// Deliberately the same lifecycle shape as the BuiltinTriangle it replaces, so
// the migration is a change of data source rather than of structure, and the
// existing presentation-surface lifecycle tests keep applying unchanged.
//
// Owns its GPU resources and must release them before the graphics device is
// shut down. `device` is borrowed for the object's whole life; `frame` is
// borrowed for one Render call and is invalid after submission or discard.
class SceneRenderer final {
public:
    SceneRenderer() = default;
    ~SceneRenderer();
    SceneRenderer(const SceneRenderer&) = delete;
    SceneRenderer& operator=(const SceneRenderer&) = delete;

    [[nodiscard]] Core::RuntimeResult Initialize(GraphicsRHI::IGraphicsDevice& device,
                                                 const GraphicsRHI::RenderSurfaceDesc& surface);
    [[nodiscard]] Core::RuntimeResult LoadSurface(const GraphicsRHI::RenderSurfaceDesc& surface);
    void UnloadSurface(std::uint64_t surfaceGeneration) noexcept;

    // Reads the snapshot only. Never touches World, never mutates the scene.
    // Composes projection * view once per frame, not once per item — the
    // column-vector order the pinned math library uses; SceneRendererTests
    // asserts the composed result against a CPU-computed expectation.
    [[nodiscard]] Core::RuntimeResult Render(const RenderCore::RenderScene& scene,
                                             GraphicsRHI::FrameContext& frame);

    void Shutdown() noexcept;
};
```

## Removed

`EngineRuntime::Private::BuiltinTriangle` is deleted once `SceneRenderer` owns
its behaviour, completing the removal strategy ADR-0007 recorded. Its geometry
moves into `Renderer`; nothing else about it survives.
