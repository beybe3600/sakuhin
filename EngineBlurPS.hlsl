// EngineBlurPS.hlsl
// Radial blur around the engine while boosting. Full-screen pass that reads
// the scene texture and smears pixels away from the engine's screen position.
// Uses SpeedLineVS.hlsl (SV_VertexID full-screen triangle, uv.y = 0 at top).
// Build output: EngineBlurPS.cso (entry point: main / profile: ps_5_0)

Texture2D    g_Scene   : register(t0);
SamplerState g_Sampler : register(s0);

cbuffer EngineBlurCB : register(b0)
{
    float2 g_Center;      // engine position in screen UV
    float  g_Aspect;      // width / height, so the falloff is a circle
    float  g_Intensity;   // 0 = off, 1 = full boost
    float  g_InnerRadius; // full strength inside this (screen-height units)
    float  g_OuterRadius; // no effect outside this
    float  g_Strength;    // blur length as a fraction of distance from center
    float  g_Padding;
};

struct PSInput
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

float4 main(PSInput input) : SV_TARGET
{
    float2 toPixel = input.uv - g_Center;
    float2 circ = float2(toPixel.x * g_Aspect, toPixel.y);
    float dist = length(circ);

    // Full strength near the engine, fading to nothing at the outer radius
    float w = (1.0 - smoothstep(g_InnerRadius, g_OuterRadius, dist)) * g_Intensity;
    if (w <= 0.001)
        return g_Scene.Sample(g_Sampler, input.uv);

    // Sample along the line from this pixel back toward the engine.
    // Length grows with distance so the streaks look like they flow outward.
    const int N = 12;
    float2 stepUV = toPixel * (g_Strength * w) / N;

    float3 sum = 0.0;
    float  wsum = 0.0;
    [unroll]
    for (int i = 0; i < N; i++)
    {
        float k = 1.0 - (float)i / N; // nearer samples count more
        sum  += g_Scene.Sample(g_Sampler, input.uv - stepUV * i).rgb * k;
        wsum += k;
    }
    return float4(sum / wsum, 1.0);
}
