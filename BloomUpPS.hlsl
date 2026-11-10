// BloomUpPS.hlsl
// ブルームの拡大パス。1段小さいバッファを3×3のテントフィルターでぼかしながら読み、
// 加算合成(ONE+ONE)で1段大きいバッファへ足し込む。
// 小さい段ほど広くぼけているので、全段を足すと芯は鋭く裾は広いにじみになる。
// 全画面パス。FullscreenVS.hlsl と対で使う。
// ビルド出力: BloomUpPS.cso (エントリ: main / プロファイル: ps_5_0)

Texture2D    g_Src     : register(t0);
SamplerState g_Sampler : register(s0);

cbuffer BloomCB : register(b0)
{
    float2 g_SrcTexel;   // 入力の1テクセルのUV幅
    float  g_Radius;     // テントの広がり(入力テクセル単位)。上げるとにじみが広がる
    float  g_Padding;
};

struct PSInput
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

float3 S(float2 uv)
{
    return g_Src.Sample(g_Sampler, uv).rgb;
}

float4 main(PSInput input) : SV_TARGET
{
    float2 uv = input.uv;
    float2 d = g_SrcTexel * g_Radius;

    float3 c = S(uv) * 4.0;
    c += (S(uv + float2(-d.x, 0)) + S(uv + float2(d.x, 0))
        + S(uv + float2(0, -d.y)) + S(uv + float2(0, d.y))) * 2.0;
    c +=  S(uv + float2(-d.x, -d.y)) + S(uv + float2(d.x, -d.y))
        + S(uv + float2(-d.x,  d.y)) + S(uv + float2(d.x,  d.y));
    return float4(c / 16.0, 1.0);
}
