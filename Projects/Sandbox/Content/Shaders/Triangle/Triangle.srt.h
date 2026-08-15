#ifndef JETENGINE_SANDBOX_TRIANGLE_SRT_H
#define JETENGINE_SANDBOX_TRIANGLE_SRT_H

// The PerFrame scene constant block. CPU mirror:
// Engine/Source/Runtime/Renderer/Private/SceneConstants.h, whose
// static_assert binds the array length to RenderCore::kMaxItems -- this
// literal must stay equal to it.
#define JETENGINE_MAX_SCENE_ITEMS 128

STRUCT(SceneConstants)
{
    DATA(float4x4, viewProjection, None);
    DATA(float4x4, world[JETENGINE_MAX_SCENE_ITEMS], None);
};

BEGIN_SRT(SrtData)
    BEGIN_SRT_SET(PerFrame)
        DECL_CBUFFER(PerFrame, CBUFFER(SceneConstants), gSceneConstants)
    END_SRT_SET(PerFrame)
END_SRT(SrtData)

#endif // JETENGINE_SANDBOX_TRIANGLE_SRT_H
