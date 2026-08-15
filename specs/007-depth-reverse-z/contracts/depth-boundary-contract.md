# Contract: Depth Buffer and Reverse-Z

**Feature**: 007-depth-reverse-z
**Authority**: [ADR-0010](../../../Docs/Architecture/Decisions/0010-depth-buffer-reverse-z.md)

Public surface changed by this feature. Constitution principle V requires
every entry to state ownership, borrow terms, and invalidation — so each does.
No new public type is created and no game-facing contract changes.

## GraphicsRHI — `Public/FrameContext.h`

```cpp
struct FrameContext final {
    std::uint64_t surfaceGeneration = 0;
    std::uint64_t frameNumber = 0;
    ICommandList* commandList = nullptr;
    RenderTargetHandle renderTarget{};

    // NEW. Borrowed on exactly renderTarget's terms: owned by the device with
    // the surface generation, valid until the frame is submitted/discarded or
    // the generation is unloaded, never destroyed by a renderer. Invalid means
    // this frame has no depth resource: every depth behaviour is skipped and
    // the frame is still valid -- the headless double's deliberate state.
    RenderTargetHandle depthTarget{};

    // IsValid() unchanged: a depth-less frame is a valid frame.
};
```

## GraphicsRHI — `Public/ICommandList.h`

```cpp
// Clears colour to `color`. When depthTarget is valid, also clears depth to
// the far-plane value of the engine's depth convention. The depth clear value
// is deliberately NOT a parameter: per-call choice is how a convention gets
// violated once, silently, in one code path. An invalid depthTarget is
// exactly today's colour-only clear. The defaults are part of the interface
// and bind statically at the ICommandList call site; implementations must not
// redeclare them with different values.
virtual void ClearRenderTarget(RenderTargetHandle renderTarget, const Color& color,
                               RenderTargetHandle depthTarget = {}) = 0;

// Signature unchanged. Binds the frame's depth target beside colour whenever
// the current frame carries one; colour-only frames bind exactly as today.
virtual void SetRenderTarget(RenderTargetHandle renderTarget) = 0;
```

## GraphicsRHI — `Public/GraphicsTypes.h`

```cpp
struct GraphicsPipelineDesc final {
    // ... existing fields unchanged ...

    // NEW. Both default false, so every existing description stays valid and
    // colour-only. The compare function is not public: it belongs to the
    // engine's depth convention, not to a pipeline, and no consumer may
    // select or observe it (ADR-0010).
    bool depthTest  = false;   // compare fragments against the surface depth buffer
    bool depthWrite = false;   // record this pipeline's depth

    // IsValid() unchanged.
};
```

## RenderCore — `Public/ViewMatrices.h` (behaviour note, signature unchanged)

```cpp
// Left-handed REVERSE-Z perspective: the near plane maps to NDC depth 1 and
// the far plane to 0, spending float precision at distance. Same inputs, same
// vertical-FOV/aspect conversion, same rejection rules as before; only the
// produced Z mapping changes. Pinned by ViewMatrixConventionTests on both
// instruction sets: near -> 1 and far -> 0 asserted through the matrix.
[[nodiscard]] Math::Mat4 MakePerspective(float verticalFovRadians, float aspectRatio,
                                         float nearPlane, float farPlane);
```

## What is deliberately not public

- The depth pixel format.
- The depth compare function (GreaterEqual) and the depth clear value (0).
- Any convention descriptor or enum. No consumer can branch on the depth
  convention, so no consumer can disagree with it.

These live in `ForgeBackend/Private` and are pinned by `ForgeBackend`'s own
private-aware tests (research R5), which is the one place allowed to see them.

## Removed / superseded

Nothing is removed. `specs/006-render-scene-boundary/windows-visual-reference.png`
is superseded by a re-captured reference with an overlapping arrangement; the
006 capture remains in history as the record of what 006 verified.
