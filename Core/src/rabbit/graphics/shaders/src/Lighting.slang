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
    return (1.0f - a2) / max(PI * -log(a2) * t, 1e-5f);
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

// Shadow bias tuning
static const float kShadowConstantBias = 0.5f;  // Depth bias applied to every surface
static const float kShadowSlopeBias    = 1.0f;  // Extra depth bias per unit of tan(angle to light)
static const float kShadowMaxSlope     = 5.0f;  // Clamp for tan(), avoids huge biases at grazing angles
static const float kShadowNormalOffset = 1.5f;  // Pushes the lookup position along the normal (scaled by sin(angle to light))

// Returns 1.0 when fully lit, 0.0 when fully in shadow.
// N is the surface normal used for the slope-scaled bias and normal offset.
public float SampleCascadedShadow(ApplyLightingCB cb, Texture2DArray<float>.Handle shadow_slices, float3 world_pos, float3 N, float view_depth)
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

    const float4x4 shadow_vp = cb.shadowVPs[cascade_idx];

    // The cascades use an orthographic projection with a rigid light view, so the length of each matrix row
    // is the world-to-NDC scale along that axis: x/y = 2 / extent, z = 1 / (far - near)
    float width, height, elements;
    shadow_slices.GetDimensions(width, height, elements);

    const float  ndc_per_world_x = length(shadow_vp[0].xyz);
    const float  ndc_per_world_y = length(shadow_vp[1].xyz);
    const float  ndc_per_world_z = length(shadow_vp[2].xyz);
    const float  texel_world     = max(2.0f / (ndc_per_world_x * width), 2.0f / (ndc_per_world_y * height));

    // Angle between the surface and the light
    const float3 L         = normalize(-cb.light.direction);
    const float  n_dot_l   = saturate(dot(N, L));
    const float  sin_theta = sqrt(1.0f - n_dot_l * n_dot_l);
    const float  tan_theta = min(sin_theta / max(n_dot_l, 1e-4f), kShadowMaxSlope);

    // Normal offset: move the lookup off the surface so it doesn't compare against its own texels
    const float3 offset_pos = world_pos + N * (texel_world * kShadowNormalOffset * sin_theta);

    // Shadow map coords
    float4 shadow_clip = mul(shadow_vp, float4(offset_pos, 1.0f));
    float3 shadow_ndc  = shadow_clip.xyz / shadow_clip.w;

    // Convert from NDC [-1,1] to UV [0,1]
    float2 shadow_uv = float2(shadow_ndc.x * 0.5f + 0.5f,
                              1.0f - (shadow_ndc.y * 0.5f + 0.5f));

    // Slope-scaled depth bias, converted from world units to shadow NDC depth
    const float bias_world = texel_world * (kShadowConstantBias + kShadowSlopeBias * tan_theta);
    const float bias       = bias_world * ndc_per_world_z;

    return SampleShadowPCF5X5(shadow_slices, shadow_uv, shadow_ndc.z, cascade_idx, bias);
}

// Surface shading
// ---------------------------------------------------------------

// Default dielectric reflectance, maps to F0 = 0.04 (IOR 1.5, glass/plastic)
static const float kDefaultReflectance = 0.5f;

// Lowest perceptual roughness allowed during shading
static const float kMinRoughness = 0.045f;

// Converts perceptual reflectance [0,1] to dielectric F0 [0,0.16] (Filament mapping).
// Examples: water 0.35, skin 0.42, glass/plastic 0.5, ruby 0.7, diamond ~1.0
public float ReflectanceToF0(float reflectance)
{
    return 0.16f * reflectance * reflectance;
}

public float3 ShadeDirectionalLight(DirectionalLight light, float3 albedo, float metallicness, float roughness, float clearcoat, float3 N, float3 V, float shadow)
{
    return ShadeDirectionalLight(light, albedo, metallicness, roughness, clearcoat, kDefaultReflectance, N, V, shadow);
}

public float3 ShadeDirectionalLight(DirectionalLight light, float3 albedo, float metallicness, float roughness, float clearcoat, float reflectance, float3 N, float3 V, float shadow)
{
    // Clamp material inputs
    metallicness = saturate(metallicness);
    roughness    = clamp(roughness, kMinRoughness, 1.0f);
    clearcoat    = saturate(clearcoat);
    reflectance  = saturate(reflectance);

    float3 L = normalize(-light.direction);

    // Dielectrics reflect a small colorless amount, metals reflect their albedo
    float3 dielectricF0 = ReflectanceToF0(reflectance);
    float3 spec_color   = lerp(dielectricF0, albedo, metallicness);
    // Only non-metals have diffuse
    float3 diff_color   = albedo * (1.0f - metallicness);
    float3 ambient      = diff_color * 0.003f;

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
                  clearcoat,
                  light.color,
                  diffuse_out,
                  specular_out);

    return ambient + (diffuse_out + specular_out) * shadow;
}
