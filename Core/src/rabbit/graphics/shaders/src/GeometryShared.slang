module GeometryShared;
import Common;
import Transform;

public struct VI_ModelGeometry
{
    public float3 position : POSITION;
    public float3 normal   : NORMAL;
    public float2 uv       : TEXCOORD0;
};

public struct PI_ModelGeometry
{
    public float4 position : SV_POSITION;
    public float3 normal   : NORMAL;
    public float2 uv       : TEXCOORD0;
    public float3 worldPos : TEXCOORD1;
};

public struct ModelTextures
{
    public Texture2D<float4>.Handle albedo;
    public Texture2D<float3>.Handle normal;
};

public struct ModelSurface
{
    public float4 albedo;
    public float3 normal;
    public float  metallicness;
    public float  roughness;
    public float  clearcoat;
};

ConstantBuffer<ModelCB> g_ModelCB;

// --------------------------------------------------------------
public PI_ModelGeometry TransformModelVertex(VI_ModelGeometry input)
{
    float3 world_pos = TransformLocalToWorld(input.position, g_ModelCB.localToWorldMat);
    float3 view_pos  = TransformWorldToView(world_pos);
    float4 clip_pos  = TransformViewToClip(view_pos);

    PI_ModelGeometry output;
    output.position = clip_pos;
    output.normal   = normalize(mul((float3x3)g_ModelCB.localToWorldMat, input.normal));
    output.uv       = input.uv;
    output.worldPos = world_pos;

    return output;
}

// --------------------------------------------------------------
public ModelSurface SampleModelSurface(PI_ModelGeometry input, ModelTextures tex)
{
    ModelSurface surface;
    surface.albedo = tex.albedo.Sample(g_WrapAnisoSampler, input.uv);

    surface.albedo.rgb *= g_ModelCB.diffuseColor.rgb;
    surface.albedo.a   *= g_ModelCB.transparencyFactor;

    if (surface.albedo.a < g_ModelCB.cutoutThreshold)
    {
        discard;
    }

    surface.normal = normalize(input.normal);
    if (g_ModelCB.normalMapType != NORMAL_MAP_TYPE_NONE)
    {
        float3 tangent_normal;
        if (g_ModelCB.normalMapType == NORMAL_MAP_TYPE_XY)
            tangent_normal = DecodeTangentNormalXY(tex.normal.Sample(g_WrapAnisoSampler, input.uv).xy * 2.0f - 1.0f);
        else
            tangent_normal = tex.normal.Sample(g_WrapAnisoSampler, input.uv) * 2.0f - 1.0f;

        surface.normal = TransformTangentToWorldNormal(tangent_normal, surface.normal, input.uv, input.worldPos);
    }

    surface.metallicness = g_ModelCB.metallicness;
    surface.roughness    = g_ModelCB.roughness;
    surface.clearcoat    = g_ModelCB.clearcoat;

    return surface;
}
