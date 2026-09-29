// エフェクト用パーティクルのピクセルシェーダー。
// 画像は使わず、形(光・炎・煙・火花)ごとに丸いグラデーションとノイズで輪郭を作る。
// 合成方法(加算/アルファ)はCPU側でブレンドステートを切り替える。
struct PS_IN
{
    float4 pos    : SV_POSITION;
    float4 color  : COLOR0;
    float2 uv     : TEXCOORD0;  // -1〜1
    float3 params : TEXCOORD1;  // x=形, y=乱数の種, z=寿命の進み具合0〜1
};

float Hash(float2 p)
{
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

float ValueNoise(float2 p)
{
    const float2 i = floor(p);
    const float2 f = frac(p);
    const float2 u = f * f * (3.0f - 2.0f * f);
    const float a = Hash(i);
    const float b = Hash(i + float2(1.0f, 0.0f));
    const float c = Hash(i + float2(0.0f, 1.0f));
    const float d = Hash(i + float2(1.0f, 1.0f));
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float Fbm(float2 p)
{
    float sum = 0.0f;
    float amp = 0.5f;
    for (int i = 0; i < 3; i++)
    {
        sum += ValueNoise(p) * amp;
        p = p * 2.03f + 17.1f;
        amp *= 0.5f;
    }
    return sum;   // おおよそ0〜0.875
}

float4 main(PS_IN input) : SV_TARGET
{
    const float2 uv = input.uv;
    const float  r = length(uv);
    const float  shape = input.params.x;
    const float  seed = input.params.y;
    const float  age = input.params.z;

    float3 rgb = input.color.rgb;
    float  alpha;

    if (shape < 0.5f)
    {
        // 光(閃光・ミサイルの噴射)。中心ほど強い柔らかな丸
        alpha = saturate(1.0f - r);
        alpha *= alpha;
    }
    else if (shape < 1.5f)
    {
        // 炎。輪郭をノイズで崩し、時間とともに模様を流す。芯は白く明るく
        const float n = Fbm(uv * 2.2f + seed * 31.7f + age * 1.8f);
        const float edge = r + (n - 0.45f) * 0.7f;
        alpha = 1.0f - smoothstep(0.35f, 0.95f, edge);
        rgb = lerp(rgb, float3(1.0f, 0.95f, 0.8f), saturate(1.0f - r * 1.6f) * (1.0f - age));
    }
    else if (shape < 2.5f)
    {
        // 煙。炎より大きい模様で輪郭をぼかし、濃淡で立体感を出す
        const float n = Fbm(uv * 1.6f + seed * 23.3f + age * 0.7f);
        const float edge = r + (n - 0.45f) * 0.8f;
        alpha = 1.0f - smoothstep(0.25f, 0.95f, edge);
        rgb *= 0.75f + n * 0.5f;
    }
    else
    {
        // 火花。縦(速度の向き)に長い筋。横方向を鋭く絞る
        const float across = saturate(1.0f - abs(uv.x));
        const float along = saturate(1.0f - abs(uv.y));
        alpha = across * across * along;
    }

    alpha *= input.color.a;
    if (alpha < 0.003f) discard;
    return float4(rgb, alpha);
}
