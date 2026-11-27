module Geometry;
import Common;
import GeometryShared;
import Transform;
import GBuffer;
import Lighting;

// GBuffer
// --------------------------------------------------------------

struct PO_GBufferEncodedOutput
{
    float4 gbuf0 : SV_Target0;
    float4 gbuf1 : SV_Target1;
};

[shader("vertex")]
PI_ModelGeometry Gbuffer(VI_ModelGeometry input)
{
    return TransformModelVertex(input);
}

[shader("pixel")]
PO_GBufferEncodedOutput Gbuffer(PI_ModelGeometry input, uniform ModelTextures u)
{
    ModelSurface surface = SampleModelSurface(input, u);

    GBuffer gbuf;
    gbuf.diffColor = float4(surface.albedo.rgb, 1.0f);
    gbuf.normal    = surface.normal;
    gbuf.depth     = LinearizeDepth(input.position.z);

    GBufferEncoded enc = EncodeGBuffer(gbuf);

    PO_GBufferEncodedOutput output;
    output.gbuf0 = enc.gbuf0;
    output.gbuf1 = enc.gbuf1;

    return output;
}

// Forward
// --------------------------------------------------------------

ConstantBuffer<ApplyLightingCB> g_ApplyLighting;

struct PixelUniforms
{
    ModelTextures                   tex;
    Texture2DArray<float>.Handle    shadowSlices;
};

[shader("vertex")]
PI_ModelGeometry Forward(VI_ModelGeometry input)
{
    return TransformModelVertex(input);
}

[shader("pixel")]
float4 Forward(PI_ModelGeometry input, uniform PixelUniforms u) : SV_Target0
{
    ModelSurface surface = SampleModelSurface(input, u.tex);

    float  view_depth = LinearizeDepth(input.position.z);
    float  shadow     = SampleCascadedShadow(g_ApplyLighting, u.shadowSlices, input.worldPos, normalize(input.normal), view_depth);
    float3 V          = normalize(GetCameraPos() - input.worldPos);
    float3 lit        = ShadeDirectionalLight(g_ApplyLighting.light, surface.albedo.rgb, surface.normal, V, shadow);

    return float4(lit, surface.albedo.a);
}