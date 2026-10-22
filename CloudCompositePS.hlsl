// CloudCompositePS.hlsl
// 半分の解像度で描いた雲(VolumeCloudPS)をシーンへ重ねる。
// 雲テクスチャは rgb = 雲が足す光、a = シーンが透けて見える割合 なので、
// ブレンドを Src * 1 + Dest * SrcAlpha にしておけば、ここでは読んで返すだけでよい。
//
// 全画面パス。FullscreenVS.hlsl と対で使う。
// ビルド出力: CloudCompositePS.cso (エントリ: main / プロファイル: ps_5_0)

Texture2D    g_Cloud   : register(t0);
SamplerState g_Sampler : register(s0); // CLAMP + LINEAR。拡大時にバイリニアでならす

struct PSInput
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

float4 main(PSInput input) : SV_TARGET
{
    return g_Cloud.Sample(g_Sampler, input.uv);
}
