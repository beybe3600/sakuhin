// 空と海に共通の背景設定。VSではb1、PSではb0に同じバッファを挿す
cbuffer BackgroundBuffer : register(b0)
{
    float2 uvScale;
    float2 uvDrift;

    float  detailScale;
    float  detailBlend;
    float  fresnelPower;
    float  fresnelStrength;

    float3 cameraPos;
    float  padding0;

    float3 horizonColor;
    float  padding1;

    float3 baseColor;
    float  padding2;
};

struct PS_IN
{
    float4 pos      : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
};

Texture2D    diffuseTexture : register(t0);
SamplerState diffuseSampler : register(s0);

float4 main(PS_IN input) : SV_TARGET
{
    // sea.pngは上端が透明グラデーションになっていて、その部分のRGBは白。
    // そのまま使うと白い帯がタイル状に並んでしまうので、アルファで素の海色へ落とす。
    // sky.pngのように全面不透明な画像では何も起きない(a=1でそのまま)。
    float4 sampled = diffuseTexture.Sample(diffuseSampler, input.uv);
    float3 color = lerp(baseColor, sampled.rgb, sampled.a);

    // 同じ絵を違う倍率でもう一枚重ねて、タイルの規則性を崩す。
    // 手持ちの画像はシームレスではないので、これが無いと格子状の継ぎ目がはっきり見える。
    // 0.37ずらしているのは、2枚のタイルの境界が同じ位置で揃わないようにするため。
    if (detailBlend > 0.0f)
    {
        // 2枚目も透明部分は0.5(掛けても明るさが変わらない値)に寄せておく
        float4 d = diffuseTexture.Sample(diffuseSampler, input.uv * detailScale + 0.37f);
        float3 detail = lerp(0.5f, d.rgb, d.a);
        color = lerp(color, color * detail * 2.0f, detailBlend);
    }

    // 空も海も平らな板なので法線は常に真上。視線ベクトルのY成分だけでフレネルが決まる。
    // 見下ろす(見上げる)ほど0で素の色、水平に近いほど1でhorizonColorに寄る。
    // 平らな面では「視線の角度」と「その点までの距離」がほぼ同義になるので、
    // これ1本で水の質感と距離フォグを兼ねられる。
    // absを取っているのは、上の空(視線は下向き)と下の海(視線は上向き)で同じ式を使うため。
    float3 viewDir = normalize(cameraPos - input.worldPos);
    float  fresnel = pow(1.0f - saturate(abs(viewDir.y)), fresnelPower) * fresnelStrength;

    color = lerp(color, horizonColor, saturate(fresnel));

    // 背景は常に不透明。sea.pngの透明部分に引きずられて背景色が抜けるのを防ぐ
    return float4(color, 1.0f);
}