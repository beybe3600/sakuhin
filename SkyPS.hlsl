// 空をテクスチャなしで描くシェーダー。
// 天頂から地平線への色のグラデーションと太陽を計算で作る。
// 雲はここでは描かず、VolumeCloudPS.hlsl(厚みのある雲)が後から重ねる。
//
// 頂点シェーダーはVertexShader_WorldUV.hlslを共用する。
// 必要なのは「このピクセルがワールドのどこか(worldPos)」だけ。

// 空と海に共通の設定(カメラ位置・地平線の色・フレネル)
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

// 空そのものの設定
cbuffer SkyBuffer : register(b1)
{
    float3 sunDirection;     // 太陽へ向かうベクトル
    float  sunSize;          // 太陽の大きさ

    float3 zenithColor;      // 真上(天頂)の色
    float  sunIntensity;     // 太陽の明るさ

    float  gradientPower;    // グラデーションのカーブ。小さいほど地平線の色が広がる
    float  skyPadding0;
    float  skyPadding1;
    float  skyPadding2;
};

struct PS_IN
{
    float4 pos      : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
};

float4 main(PS_IN input) : SV_TARGET
{
    float3 toPixel = input.worldPos - cameraPos;
    float  dist = length(toPixel);
    float3 viewDir = toPixel / max(dist, 0.0001);

    // viewDir.yは上を向くほど1に近づく。
    // 板は常にカメラの真上にあるので、これが「見上げている度合い」になる。
    float up = saturate(abs(viewDir.y));

    // ---- 1. 空のグラデーション ----
    // 天頂は濃い青、地平線に近づくほど淡い色へ。
    // gradientPowerを小さくすると淡い色の帯が広くなり、霞んだ空気感が出る。
    float3 color = lerp(horizonColor, zenithColor, pow(up, gradientPower));

    // ---- 2. 太陽 ----
    // 視線と太陽の向きが一致するほど明るくする。
    // 芯(disc)と、その周りに広がる暈(glow)の2段構えにすると空気の散乱らしくなる。
    float3 sunDir = normalize(sunDirection);
    float  sunDot = saturate(dot(viewDir, sunDir));

    float glow = pow(sunDot, 8.0) * 0.35;
    float disc = smoothstep(1.0 - sunSize, 1.0 - sunSize * 0.25, sunDot);
    color += (glow + disc) * sunIntensity;

    // ---- 3. 地平線へ溶かす ----
    // 海と同じ式。同じhorizonColorを使うので、空と海の境目が消えて地平線が1本になる。
    float fresnel = saturate(pow(1.0 - up, fresnelPower) * fresnelStrength);
    color = lerp(color, horizonColor, fresnel);

    return float4(color, 1.0);
}
