module Lighting;
import Common;

static const float PI = 3.14159265358979323846f;

// Blinn-Phong
// ---------------------------------------------------------------

public float RoughnessToShininess(float roughness)
{
    return max(0.001f, (2.0f / (roughness * roughness)) - 2.0f);
}

// Blinn-Phong model with some modifications to make both diffuse 
// and specular lighting have better energy conservation (Cook-Torrance).
public void GetBlinnPhongBRDF(in float3 N,
                       in float3 V,
                       in float3 L,
                       in float3 base_color,
                       in float3 specular_color,
                       in float  shininess,
                       in float3 light_color,
                       out float3 diffuse,
                       out float3 specular)
{
    float3 H = normalize(V + L);

    float NdotL = saturate(dot(N, L));
    float NdotH = saturate(dot(N, H));

    // Diffuse
    diffuse = base_color * (NdotL / PI) * light_color;

    // Specular
    float spec = pow(NdotH, shininess);
    float normalization = (shininess + 2.0f) / (2.0f * PI);

    specular = specular_color * spec * normalization * NdotL * light_color;
}

// Disney BRDF
// ---------------------------------------------------------------

float SchlickFresnel(float u)
{
    float m = clamp(1.0f - u, 0.0f, 1.0f);
    float m2 = m * m;
    return m2 * m2 * m; // pow(m,5)
}

float Gtr1(float NdotH, float alpha)
{
    alpha = min(alpha, 0.999f);

    float a2 = alpha * alpha;
    float t = 1.0f + (a2 - 1.0f) * NdotH * NdotH;
    return (a2 - 1.0f) / max(PI * log(a2) * t, 1e-5f);
}

float Gtr2(float NdotH, float alpha)
{
    float a2 = alpha * alpha;
    float t = NdotH * NdotH * (a2 - 1.0f) + 1.0f;
    return a2 / (PI * t * t);
}

float SmithGGX(float NdotV, float alpha)
{
    float a2 = alpha * alpha;
    float b = NdotV * NdotV;
    return 1.0f / (NdotV + sqrt(a2 + (1.0f - a2) * b));
}

float SmithGGXAnisotropy(float NdotV, float ax)
{
    return 1.0f / (NdotV + sqrt(ax * ax * (1 - NdotV * NdotV) + NdotV * NdotV));
}

float GeometrySpecAA(float3 N, float roughness)
{
    // The higher the more aggressive the filtering, but blurrier reflections
    const float k = 0.3f;

    float3 dndu = ddx(N);
    float3 dndv = ddy(N);

    float variance = max(dot(dndu, dndu), dot(dndv, dndv));

    float r2 = roughness * roughness;
    r2 += variance * k;

    return saturate(sqrt(r2));
}

public void GetDisneyBRDF(in float3 N,
                   in float3 V,
                   in float3 L,
                   in float3 base_color,
                   in float3 specular_color,
                   in float  roughness,
                   in float  clearcoat_strength,
                   in float3 light_color,
                   out float3 diffuse,
                   out float3 specular)
{
    float3 H = normalize(V + L);

    float NdotL = saturate(dot(N, L));
    float NdotV = saturate(dot(N, V));
    float NdotH = saturate(dot(N, H));
    float LdotH = saturate(dot(L, H));

    // Diffuse (Disney Burley)
    float FL = SchlickFresnel(NdotL);
    float FV = SchlickFresnel(NdotV);
    float Fss90 = LdotH * LdotH * roughness;
    float Fss = lerp(1.0f, Fss90, FL) * lerp(1.0f, Fss90, FV);
    float diffuse_term = (1.0f / PI) * Fss;

    diffuse = base_color * diffuse_term * NdotL * light_color;

    float filtered_roughness = GeometrySpecAA(N, roughness);

    // Specular (GGX Cook-Torrance)
    float alpha = max(0.001f, filtered_roughness * filtered_roughness);
    float D = Gtr2(NdotH, alpha);
    float FH = SchlickFresnel(LdotH);
    float3 F = lerp(specular_color, 1.0f.xxx, FH);
    float G = SmithGGXAnisotropy(NdotL, alpha) * SmithGGXAnisotropy(NdotV, alpha);
    float3 spec_term = D * G * F;

    specular = spec_term * NdotL * light_color;

    // Clearcoat
    float Dr = Gtr1(NdotH, 0.01f);
    float Fr = lerp(0.04f, 1.0f, FH);
    float Gr = SmithGGX(NdotL, 0.25f) * SmithGGX(NdotV, 0.25f);
    float clearcoat = clearcoat_strength * 0.25f * Dr * Fr * Gr;

    specular += clearcoat * NdotL * light_color;
}

// Shadow Sampling
// ---------------------------------------------------------------

public float SampleShadowPCF5X5(Texture2DArray<float>.Handle shadow_slices, float2 uv, float depth, float slice, float bias)
{
    float width, height, elements;
    shadow_slices.GetDimensions(width, height, elements);
    float2 texel_size = 1.0f / float2(width, height);

    // 5x5 kernel around UV
    float sum = 0.0f;
    [unroll]
    for (int y = -2; y <= 2; y++)
    {
        [unroll]
        for (int x = -2; x <= 2; x++)
        {
            float2 offset = float2(x, y) * texel_size;
            float sample_depth = shadow_slices.Sample(g_ClampAnisoSampler, float3(uv + offset, slice));

            // Standard depth test with bias
            sum += (sample_depth > (depth - bias)) ? 1.0f : 0.0f;
        }
    }

    return sum / 25.0f; // Normalize to [0,1]
}

// Cascaded shadows
// ---------------------------------------------------------------

// Returns 1.0 when fully lit, 0.0 when fully in shadow.
public float SampleCascadedShadow(ApplyLightingCB cb, Texture2DArray<float>.Handle shadow_slices, float3 world_pos, float view_depth)
{
    // Find cascade
    int cascade_idx = -1;
    for (uint i = 0; i < min(cb.cascades, MAX_NUM_CASCADES); ++i)
    {
        if (view_depth <= cb.cascadeSplits[i])
        {
            cascade_idx = i;
            break;
        }
    }

    if (cascade_idx < 0)
    {
        return 1.0f;
    }

    // Shadow map coords
    float4 shadow_clip = mul(cb.shadowVPs[cascade_idx], float4(world_pos, 1.0f));
    float3 shadow_ndc  = shadow_clip.xyz / shadow_clip.w;

    // Convert from NDC [-1,1] to UV [0,1]
    float2 shadow_uv = float2(shadow_ndc.x * 0.5f + 0.5f,
                              1.0f - (shadow_ndc.y * 0.5f + 0.5f));

    return SampleShadowPCF5X5(shadow_slices, shadow_uv, shadow_ndc.z, cascade_idx, 0.005f);
}

// Surface shading
// ---------------------------------------------------------------

public float3 ShadeDirectionalLight(DirectionalLight light, float3 albedo, float3 N, float3 V, float shadow)
{
    // TODO: Get these from the material
    float specularity  = 0.5f;
    float metallicness = 0.6f;
    float roughness    = 0.4f;

    float3 L = normalize(-light.direction);

    // Setup Colors
    float3 dielectricF0 = 0.08f * specularity;
    float3 spec_color   = lerp(dielectricF0, albedo, metallicness);
    // Only non-metals have diffuse
    float3 diff_color   = albedo * (1.0f - metallicness);
    float3 ambient      = albedo * 0.003f;

    float3 diffuse_out;
    float3 specular_out;

    // GetBlinnPhongBRDF(N, V, L,
    //                   diff_color,
    //                   spec_color,
    //                   RoughnessToShininess(roughness),
    //                   light.color,
    //                   diffuse_out,
    //                   specular_out);
    GetDisneyBRDF(N, V, L,
                  diff_color,
                  spec_color,
                  roughness,
                  0.0f,
                  light.color,
                  diffuse_out,
                  specular_out);

    return ambient + (diffuse_out + specular_out) * shadow;
}
