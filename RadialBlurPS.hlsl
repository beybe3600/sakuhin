// RadialBlurPS.hlsl
// Applies a radial (zoom) blur to the speed line texture (speedLineSRV),
// which was rendered to an offscreen render target by DrawSpeedLines() pass 1.
// This softens the hard manga-style lines into a jet-like motion blur.
// Build output: RadialBlurPS.cso (entry point: main / profile: ps_5_0)

Texture2D g_SpeedLineTex : register(t0);
SamplerState g_LinearSampler : register(s0);

cbuffer RadialBlurCB : register(b0)
{
    float2 g_Center; // Blur center in UV space (vanishing point). e.g. (0.5, 0.45)
    float g_BlurStrength; // Radial blur strength. Try values around 0.03 to 0.15
    int g_SampleCount; // Number of samples along the radial direction. 8 to 16 is typical
};

// Extra tangential (perpendicular-to-radius) spread, in UV units.
// The speed lines already point straight at g_Center, so blurring purely
// along that same radial direction only smears each line into itself and
// never softens its edges. Sampling slightly to the side (tangentially)
// is what actually blurs the line's thickness/silhouette.
//
// Both the tangential spread and the radial pull are scaled up the farther
// a pixel is from g_Center, so the effect stays subtle near the ship and
// grows stronger toward the screen edges (like a real zoom/motion blur).
static const float TANGENT_SPREAD_MIN = 0.002; // spread near the center
static const float TANGENT_SPREAD_MAX = 0.14; // spread at the far edge of the screen
static const int TANGENT_TAPS = 3; // samples per side, plus the center tap
static const float EDGE_DISTANCE = 7.0; // UV distance considered "fully at the edge"

struct PSInput
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

float SampleInBounds(float2 uv)
{
    return (uv.x >= 0.0 && uv.x <= 1.0 && uv.y >= 0.0 && uv.y <= 1.0) ? 1.0 : 0.0;
}

float4 main(PSInput input) : SV_TARGET
{
    float2 uv = input.uv;
    float2 dir = uv - g_Center;
    float dist = length(dir);

    float2 radialDir = normalize(dir + 1e-5); // avoid div-by-zero at the exact center
    float2 tangent = float2(-radialDir.y, radialDir.x); // perpendicular to the radial direction

    // 0 near the center, 1 at/after EDGE_DISTANCE
    float edgeFactor = saturate(dist / EDGE_DISTANCE);

    // Blend the tangential spread and the radial strength based on how close
    // to the edge this pixel is, so the outer part of the screen blurs more.
    float tangentSpread = lerp(TANGENT_SPREAD_MIN, TANGENT_SPREAD_MAX, edgeFactor);
    float radialStrength = g_BlurStrength * lerp(0.5, 1.6, edgeFactor);

    float4 colorSum = float4(0, 0, 0, 0);
    float weightSum = 0.0;

    int count = max(g_SampleCount, 1);

    [unroll]
    for (int i = 0; i < 16; i++)
    {
        if (i >= count)
            break;

        // Step inward along the radial direction (this gives the "speed" streak feel)
        float scale = 1.0 - radialStrength * (float(i) / float(max(count - 1, 1)));
        float2 baseUV = g_Center + dir * scale;
        float baseWeight = 1.0 - (float(i) / float(count));

        // At each radial step, also fan out a little sideways so the line's
        // edges actually soften instead of staying knife-sharp.
        [unroll]
        for (int t = -TANGENT_TAPS; t <= TANGENT_TAPS; t++)
        {
            float tOffset = (float(t) / float(TANGENT_TAPS)) * tangentSpread;
            float2 sampleUV = baseUV + tangent * tOffset;

            float inBounds = SampleInBounds(sampleUV);
            // Gentle falloff for taps further from the line center
            float tWeight = 1.0 - abs(float(t) / float(TANGENT_TAPS + 1));
            float weight = baseWeight * tWeight * inBounds;

            colorSum += g_SpeedLineTex.Sample(g_LinearSampler, saturate(sampleUV)) * weight;
            weightSum += weight;
        }
    }

    float4 result = colorSum / max(weightSum, 0.0001);

    return result;
}
