// ExhaustPS.hlsl
// Engine exhaust cone, colored entirely in the shader (no texture).
// The mesh is authored so that uv.x = 0 at the nozzle and 1 at the tip,
// which gives the gradient along the length of the flame.
// Drawn with additive blending, so alpha controls how much is added.
// Build output: ExhaustPS.cso (entry point: main / profile: ps_5_0)

cbuffer ExhaustCB : register(b0)
{
    float3 g_ColorNear; // color at the nozzle
    float  g_Intensity; // overall brightness, driven by throttle
    float3 g_ColorFar;  // color at the tip
    float  g_Padding;
};

struct PSInput
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

float4 main(PSInput input) : SV_TARGET
{
    float t = saturate(input.uv.x); // 0 = nozzle, 1 = tip

    float3 col = lerp(g_ColorNear, g_ColorFar, t) * g_Intensity;

    // Fade toward the tip so the cone does not end in a hard rim.
    float fade = (1.0 - t) * (1.0 - t);

    return float4(col, fade);
}
