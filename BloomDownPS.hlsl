// BloomDownPS.hlsl
// ブルームの縮小パス。13タップ(Call of Duty: Advanced Warfare方式)で1段小さいバッファへ描く。
// 2×2の箱を5つ重ねた形で、単純な4点平均よりちらつきと角ばりが出にくい。
// 最初の段(シーン→1/2)だけ箱ごとに 1/(1+輝度) の重み(Karis平均)を付け、
// 1ピクセルだけ極端に明るい点が点滅しながら大きくにじむのを防ぐ。
// 全画面パス。FullscreenVS.hlsl と対で使う。
// ビルド出力: BloomDownPS.cso (エントリ: main / プロファイル: ps_5_0)

Texture2D    g_Src     : register(t0);
SamplerState g_Sampler : register(s0);

cbuffer BloomCB : register(b0)
{
    float2 g_SrcTexel;   // 入力の1テクセルのUV幅
    float  g_FirstPass;  // 1 = シーンからの最初の縮小
    float  g_Padding;
};

struct PSInput
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

float3 Tap(float2 uv, float2 offset)
{
    float3 c = g_Src.Sample(g_Sampler, uv + offset * g_SrcTexel).rgb;
    // 浮動小数のRTはNaNや極端な値を残しうる。ぼかすと四角い塊に広がるのでここで止める。
    // isnan()は最適化で消されるので、ビット列で判定する(指数部が全部1で仮数部が0以外ならNaN)
    if (any((asuint(c) & 0x7FFFFFFF) > 0x7F800000)) c = 0.0;
    return clamp(c, 0.0, 1000.0);
}

float Karis(float3 c)
{
    return 1.0 / (1.0 + dot(c, float3(0.2126, 0.7152, 0.0722)));
}

float4 main(PSInput input) : SV_TARGET
{
    float2 uv = input.uv;
    float3 a = Tap(uv, float2(-2, -2)), b = Tap(uv, float2(0, -2)), c = Tap(uv, float2(2, -2));
    float3 d = Tap(uv, float2(-1, -1)), e = Tap(uv, float2(1, -1));
    float3 f = Tap(uv, float2(-2,  0)), g = Tap(uv, float2(0,  0)), h = Tap(uv, float2(2,  0));
    float3 i = Tap(uv, float2(-1,  1)), j = Tap(uv, float2(1,  1));
    float3 k = Tap(uv, float2(-2,  2)), l = Tap(uv, float2(0,  2)), m = Tap(uv, float2(2,  2));

    float3 box0 = (d + e + i + j) * 0.25;   // 中央(重み0.5)
    float3 box1 = (a + b + f + g) * 0.25;   // 左上(重み0.125、以下同じ)
    float3 box2 = (b + c + g + h) * 0.25;   // 右上
    float3 box3 = (f + g + k + l) * 0.25;   // 左下
    float3 box4 = (g + h + l + m) * 0.25;   // 右下

    float w0 = 0.5, w1 = 0.125, w2 = 0.125, w3 = 0.125, w4 = 0.125;
    if (g_FirstPass > 0.5)
    {
        w0 *= Karis(box0); w1 *= Karis(box1); w2 *= Karis(box2);
        w3 *= Karis(box3); w4 *= Karis(box4);
    }
    float3 col = (box0 * w0 + box1 * w1 + box2 * w2 + box3 * w3 + box4 * w4)
               / (w0 + w1 + w2 + w3 + w4);
    return float4(col, 1.0);
}
