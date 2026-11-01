#ifndef JETENGINE_UNLIT_SRT_H
#define JETENGINE_UNLIT_SRT_H
STRUCT(DrawBatchConstants)
{
    DATA(float4x4, viewProjection, None);
    DATA(float4x4, world[128], None);
};
BEGIN_SRT(UnlitResources)
    BEGIN_SRT_SET(Persistent)
        DECL_SAMPLER(Persistent, SamplerState, gMaterialSampler)
    END_SRT_SET(Persistent)
    BEGIN_SRT_SET(PerFrame)
        DECL_CBUFFER(PerFrame, CBUFFER(DrawBatchConstants), gDrawBatch)
    END_SRT_SET(PerFrame)
    BEGIN_SRT_SET(PerBatch)
        DECL_TEXTURE(PerBatch, Tex2D(float4), gBaseTexture)
    END_SRT_SET(PerBatch)
END_SRT(UnlitResources)
#endif
