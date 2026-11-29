module GBuffer;
import Common;

public struct GBuffer
{
    public float3 diffColor;
    public float3 normal;
    public float  metallicness;
    public float  roughness;
    public float  clearcoat;
    public float  depth;
};

// --------------------------------------------------------------

public static const uint GBUFFER_NUM_SLOTS = 2;

public struct GBufferEncoded
{
    public uint2 gbuf[GBUFFER_NUM_SLOTS];
};

public struct GBufferTexHandles
{
    Texture2D<uint2>.Handle gbuf[GBUFFER_NUM_SLOTS];
};

public struct GBufferRwTexHandles
{
    RWTexture2D<uint2>.Handle gbuf[GBUFFER_NUM_SLOTS];
};

// --------------------------------------------------------------

struct GBufferLayoutDesc
{
    uint slot;
    uint dword;
    uint bits;
    uint shift;
}

//                                                                 Slot  DWord  Bits  Shift
static const GBufferLayoutDesc g_GBufferLayoutDesc_DiffColor    = { 0,   0,     32,    0 };
static const GBufferLayoutDesc g_GBufferLayoutDesc_Normal       = { 0,   1,     32,    0 };

static const GBufferLayoutDesc g_GBufferLayoutDesc_Metallicness = { 1,   0,      8,    0 };
static const GBufferLayoutDesc g_GBufferLayoutDesc_Roughness    = { 1,   0,      8,    8 };
static const GBufferLayoutDesc g_GBufferLayoutDesc_Clearcoat    = { 1,   0,      8,   16 };
static const GBufferLayoutDesc g_GBufferLayoutDesc_Extra        = { 1,   0,      8,   24 }; // Unused

static const GBufferLayoutDesc g_GBufferLayoutDesc_Depth        = { 1,   1,     32,    0 };

// --------------------------------------------------------------

uint ExtractEncoded(uniform GBufferLayoutDesc desc, GBufferEncoded enc)
{
    uint mask = desc.bits < 32 ? ((1U << desc.bits) - 1) : 0xFFFFFFFF;
    return enc.gbuf[desc.slot][desc.dword] >> desc.shift & mask;
}

void InsertEncoded(uniform GBufferLayoutDesc desc, inout GBufferEncoded enc, uint value)
{
    uint mask = desc.bits < 32 ? ((1U << desc.bits) - 1) : 0xFFFFFFFF;
    enc.gbuf[desc.slot][desc.dword] &= ~(mask << desc.shift);
    enc.gbuf[desc.slot][desc.dword] |= (value & mask) << desc.shift;
}

uint PackUNorm(float input, uint shift, uint num_bits, float dither)
{
    uint mask = num_bits == 32 ? 0xFFFFFFFF : ((1U << num_bits) - 1);
    return uint(saturate(input) * float(mask) + dither) << shift;
}

float UnpackUNorm(uint enc_input, uint shift, uint num_bits)
{
    uint mask = num_bits == 32 ? 0xFFFFFFFF : ((1U << num_bits) - 1);
    enc_input = (enc_input >> shift) & mask;
    return float(enc_input) / float(mask);
}

void InsertUNorm(uniform GBufferLayoutDesc desc, inout GBufferEncoded enc, float value)
{
    InsertEncoded(desc, enc, PackUNorm(value, 0, desc.bits, 0.5f));
}

float ExtractUNorm(uniform GBufferLayoutDesc desc, GBufferEncoded enc)
{
    return UnpackUNorm(ExtractEncoded(desc, enc), 0, desc.bits);
}

// --------------------------------------------------------------

public void EncodeDiffColor(inout GBufferEncoded enc, float3 diff_color)
{
    uint packed = PackUNorm(diff_color.r,  0, 11, 0.5f)
                | PackUNorm(diff_color.g, 11, 11, 0.5f)
                | PackUNorm(diff_color.b, 22, 10, 0.5f);
    InsertEncoded(g_GBufferLayoutDesc_DiffColor, enc, packed);
}

public float3 DecodeDiffColor(GBufferEncoded enc)
{
    uint packed = ExtractEncoded(g_GBufferLayoutDesc_DiffColor, enc);
    return float3(UnpackUNorm(packed,  0, 11),
                  UnpackUNorm(packed, 11, 11),
                  UnpackUNorm(packed, 22, 10));
}

// Octahedral normal encoding
public void EncodeNormal(inout GBufferEncoded enc, float3 normal)
{
    float3 n   = normal / (abs(normal.x) + abs(normal.y) + abs(normal.z));
    float2 oct = n.xy;
    if (n.z < 0.0f)
    {
        oct = (1.0f - abs(n.yx)) * float2(n.x >= 0.0f ? 1.0f : -1.0f, n.y >= 0.0f ? 1.0f : -1.0f);
    }
    oct = oct * 0.5f + 0.5f;

    uint packed = PackUNorm(oct.x,  0, 16, 0.5f)
                | PackUNorm(oct.y, 16, 16, 0.5f);
    InsertEncoded(g_GBufferLayoutDesc_Normal, enc, packed);
}

public float3 DecodeNormal(GBufferEncoded enc)
{
    uint   packed = ExtractEncoded(g_GBufferLayoutDesc_Normal, enc);
    float2 oct    = float2(UnpackUNorm(packed,  0, 16),
                           UnpackUNorm(packed, 16, 16)) * 2.0f - 1.0f;

    float3 n = float3(oct, 1.0f - abs(oct.x) - abs(oct.y));
    float  t = saturate(-n.z);
    n.x += n.x >= 0.0f ? -t : t;
    n.y += n.y >= 0.0f ? -t : t;
    return normalize(n);
}

public void  EncodeMetallicness(inout GBufferEncoded enc, float metallicness) { InsertUNorm(g_GBufferLayoutDesc_Metallicness, enc, metallicness); }
public float DecodeMetallicness(GBufferEncoded enc)                           { return ExtractUNorm(g_GBufferLayoutDesc_Metallicness, enc); }

public void  EncodeRoughness(inout GBufferEncoded enc, float roughness)       { InsertUNorm(g_GBufferLayoutDesc_Roughness, enc, roughness); }
public float DecodeRoughness(GBufferEncoded enc)                              { return ExtractUNorm(g_GBufferLayoutDesc_Roughness, enc); }

public void  EncodeClearcoat(inout GBufferEncoded enc, float clearcoat)       { InsertUNorm(g_GBufferLayoutDesc_Clearcoat, enc, clearcoat); }
public float DecodeClearcoat(GBufferEncoded enc)                              { return ExtractUNorm(g_GBufferLayoutDesc_Clearcoat, enc); }

public void  EncodeDepth(inout GBufferEncoded enc, float depth)               { InsertEncoded(g_GBufferLayoutDesc_Depth, enc, asuint(depth)); }
public float DecodeDepth(GBufferEncoded enc)                                  { return asfloat(ExtractEncoded(g_GBufferLayoutDesc_Depth, enc)); }

// --------------------------------------------------------------

public GBufferEncoded EncodeGBuffer(GBuffer gbuf)
{
    GBufferEncoded enc;
    for (uint i = 0; i < GBUFFER_NUM_SLOTS; ++i)
    {
        enc.gbuf[i] = 0;
    }

    EncodeDiffColor(enc, gbuf.diffColor);
    EncodeNormal(enc, gbuf.normal);
    EncodeMetallicness(enc, gbuf.metallicness);
    EncodeRoughness(enc, gbuf.roughness);
    EncodeClearcoat(enc, gbuf.clearcoat);
    EncodeDepth(enc, gbuf.depth);

    return enc;
}

public GBuffer DecodeGBuffer(GBufferEncoded enc)
{
    GBuffer gbuf;
    gbuf.diffColor    = DecodeDiffColor(enc);
    gbuf.normal       = DecodeNormal(enc);
    gbuf.metallicness = DecodeMetallicness(enc);
    gbuf.roughness    = DecodeRoughness(enc);
    gbuf.clearcoat    = DecodeClearcoat(enc);
    gbuf.depth        = DecodeDepth(enc);
    return gbuf;
}

public GBuffer SampleGBuffer(GBufferTexHandles handles, uint2 screen_coord)
{
    GBufferEncoded enc;
    for (uint i = 0; i < GBUFFER_NUM_SLOTS; ++i)
    {
        enc.gbuf[i] = handles.gbuf[i].Load(int3(screen_coord, 0));
    }
    return DecodeGBuffer(enc);
}

public GBuffer SampleRwGBuffer(GBufferRwTexHandles handles, uint2 screen_coord)
{
    GBufferEncoded enc;
    for (uint i = 0; i < GBUFFER_NUM_SLOTS; ++i)
    {
        enc.gbuf[i] = handles.gbuf[i][screen_coord];
    }
    return DecodeGBuffer(enc);
}

public void WriteGBuffer(GBufferRwTexHandles handles, GBuffer gbuf, uint2 screen_coord)
{
    GBufferEncoded enc = EncodeGBuffer(gbuf);
    for (uint i = 0; i < GBUFFER_NUM_SLOTS; ++i)
    {
        handles.gbuf[i][screen_coord] = enc.gbuf[i];
    }
}
