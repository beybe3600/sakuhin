// 海上の岩を描くピクセルシェーダー。
// テクスチャの色に、海と同じ高さフォグ(SceneFog.hlsli)を掛ける。
// 海にも同じ霧が掛かっているので、遠くの岩は後ろの海と一緒に霧に沈む。
//
// さらに描く距離の端に近づいたら、岩を半透明にして消す。
// 霧だけでは端の岩が完全には消えないので、そこで急に現れる(ポッと出る)のを隠す。
// 岩は海の後に描くので、半透明にすると後ろの海(霧つき)がそのまま透けて見える。

#include "SceneFog.hlsli"

Texture2D    diffuseTexture : register(t0);
SamplerState diffuseSampler : register(s0);

struct PS_IN
{
    float4 pos      : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
};

float4 main(PS_IN input) : SV_TARGET
{
    float4 color = diffuseTexture.Sample(diffuseSampler, input.uv);
    color.rgb = ApplySceneFog(color.rgb, input.worldPos);

    float dist = length(input.worldPos - fogCameraPos);
    color.a *= 1.0 - smoothstep(fogFadeStart, fogFadeEnd, dist);

    return color;
}
