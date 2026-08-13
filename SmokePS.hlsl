// SmokePS.hlsl
cbuffer SmokeCB : register(b0)
{
    float3 g_Color; // usually (1,1,1) for white smoke
    float g_Alpha; // per-particle alpha, fades out over the particle's life
};

struct PSInput
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

float4 main(PSInput input) : SV_TARGET
{
    return float4(g_Color, g_Alpha);
}