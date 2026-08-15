# SceneFramework

- Status: optional planned boundary
- Owns: scene composition and scene serialization policy — what a level contains and how it persists
- Does not own: the transform hierarchy or render-scene extraction. Both belong to the World Runtime layer (`Engine/Source/Runtime/World`), per [09-runtime-layers.md](../../../Docs/Architecture/09-runtime-layers.md) and [ADR-0009](../../../Docs/Architecture/Decisions/0009-render-scene-boundary.md)
- Allowed dependencies: `GameFramework`, public `Asset` and `RenderCore` contracts
- Forbidden dependencies: native GPU objects and project-specific scene logic
