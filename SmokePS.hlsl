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
    // Fade out from the center of the quad toward its edges so the
    // hard square silhouette turns into a soft round puff instead.
    float2 centered = input.uv - float2(0.5, 0.5);
    float dist = length(centered) * 2.0; // 0 at center, 1 at the quad's edge

    // smoothstep gives a soft falloff; anything past 1.0 (corners) is fully cut
    float radialFade = 1.0 - smoothstep(0.35, 1.0, dist);

    float finalAlpha = g_Alpha * radialFade;

    return float4(g_Color, finalAlpha);
}
