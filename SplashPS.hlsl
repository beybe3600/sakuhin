// 水しぶきの1粒。SmokePSと同じく板の中心から縁へ向けて薄くし、丸い粒に見せる。
cbuffer SplashCB : register(b0)
{
    float3 g_Color;
    float  g_Alpha;
    float  g_SeaLevel;   // これより下のピクセルは捨てる
    float3 g_Padding;
};

struct PSInput
{
    float4 pos      : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
};

float4 main(PSInput input) : SV_TARGET
{
    // 海は深度を書かないので、水面下に入った部分が海の上に重なって見えてしまう。
    // 深度で隠せない分、ここで自分で捨てる
    clip(input.worldPos.y - g_SeaLevel);

    float d = length(input.uv - 0.5) * 2.0;   // 中心0、板の縁1
    float a = g_Alpha * (1.0 - smoothstep(0.3, 1.0, d));

    // 芯は白く、縁はわずかに海の色へ寄せる
    float3 c = lerp(g_Color, g_Color * float3(0.75, 0.88, 0.95), smoothstep(0.0, 1.0, d));
    return float4(c, a);
}
