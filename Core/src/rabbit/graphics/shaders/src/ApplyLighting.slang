module ApplyLighting;
import Common;
import Transform;
import Lighting;
import GBuffer;

ConstantBuffer<ApplyLightingCB> g_ApplyLighting;

struct Handles
{
    GBufferTexHandles               gbuf;
    Texture2DArray<float>.Handle    shadowSlices;
    RWTexture2D<float4>.Handle      output;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void ApplyLightingDeferred(uint2 screen_coord : SV_DispatchThreadID,
                              uniform Handles handles)
{
    GBuffer gbuf = SampleGBuffer(handles.gbuf, screen_coord);

    float view_depth = gbuf.depth;

    if (view_depth <= 0.00001f)
    {
        // Bail out, nothing to light up
        return;
    }

    float2 uv = TransformPixelCoordsToScreenUVs(screen_coord);
    float3 world_pos = TransformScreenUVsToWorld(uv, view_depth, false);

    float  shadow = SampleCascadedShadow(g_ApplyLighting, handles.shadowSlices, world_pos, gbuf.normal, view_depth);
    float3 V      = normalize(GetCameraPos() - world_pos);
    float3 lit    = ShadeDirectionalLight(g_ApplyLighting.light, gbuf.diffColor, gbuf.metallicness, gbuf.roughness, gbuf.clearcoat, gbuf.normal, V, shadow);

    handles.output[screen_coord] = float4(lit, 1.0f);
}
