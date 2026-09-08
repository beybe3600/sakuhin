// 空をテクスチャなしで描くシェーダー。
// 天頂から地平線への色のグラデーション、太陽、流れる雲をすべて計算で作る。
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
    float  time;             // 経過秒。これが増えることで雲が流れる
    float  cloudScale;       // 1 / 雲の大きさ。大きいほど雲が細かい
    float  cloudCoverage;    // 雲の量 0(快晴)?1(曇天)
    float  cloudSpeed;       // 雲が流れる速さ

    float3 sunDirection;     // 太陽へ向かうベクトル
    float  sunSize;          // 太陽の大きさ

    float3 zenithColor;      // 真上(天頂)の色
    float  sunIntensity;     // 太陽の明るさ

    float3 cloudColor;       // 雲の色
    float  cloudSoftness;    // 雲の輪郭のぼかし

    float  gradientPower;    // グラデーションのカーブ。小さいほど地平線の色が広がる
    float  cloudDetailFade;  // 遠景で雲のオクターブを落とす速さ
    float  skyPadding0;
    float  skyPadding1;
};

struct PS_IN
{
    float4 pos      : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
};

// ---- 値ノイズ。CloudPS.hlsl / SeaPS.hlsl と同じ作り ----
float skyHash(float2 p)
{
    p = frac(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return frac(p.x * p.y);
}

float skyNoise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * (3.0 - 2.0 * f);

    float a = skyHash(i);
    float b = skyHash(i + float2(1, 0));
    float c = skyHash(i + float2(0, 1));
    float d = skyHash(i + float2(1, 1));

    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

// 雲のもとになる濃淡。海と違って峰を尖らせず、ふわっとした塊のままにする。
// detailは「何オクターブ使うか」で、遠景ほど少なくする。
float skyFbm(float2 p, float detail)
{
    const float2x2 rot = float2x2(0.80, -0.60,
                                  0.60,  0.80);
    float amp = 0.5;
    float sum = 0.0;
    float norm = 0.0;

    [unroll]
    for (int i = 0; i < 5; i++)
    {
        float w = saturate(detail - (float)i);

        sum  += skyNoise(p) * amp * w;
        norm += amp * w;

        p = mul(rot, p) * 2.0;
        amp *= 0.5;
    }
    return sum / max(norm, 0.0001);
}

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

    // ---- 3. 雲 ----
    // 遠いほどオクターブを減らす。減らさないと地平線際の雲がざらついたノイズになる。
    float detail = clamp(5.0 - dist * cloudDetailFade, 1.0, 5.0);

    // ワールド座標から雲の位置を決めるので、飛ぶと雲が後ろへ流れる。
    // timeぶんずらすと、止まっていても雲そのものがゆっくり動く。
    float2 cp = input.worldPos.xz * cloudScale + float2(time * cloudSpeed, time * cloudSpeed * 0.3);

    float n = skyFbm(cp, detail);

    // coverageを閾値にして、濃いところだけを雲として残す
    float density = smoothstep(1.0 - cloudCoverage - cloudSoftness,
                               1.0 - cloudCoverage + cloudSoftness,
                               n);

    // 地平線の際では雲を消す。
    // 板を真横から見る形になり、雲が無限に引き伸ばされて筋になってしまうため。
    density *= smoothstep(0.02, 0.25, up);
    density *= saturate(detail - 0.5);

    // 太陽側の雲は明るく縁取る
    float3 litCloud = cloudColor + disc * 0.2 + glow * 0.5;
    color = lerp(color, litCloud, saturate(density));

    // ---- 4. 地平線へ溶かす ----
    // 海と同じ式。同じhorizonColorを使うので、空と海の境目が消えて地平線が1本になる。
    float fresnel = saturate(pow(1.0 - up, fresnelPower) * fresnelStrength);
    color = lerp(color, horizonColor, fresnel);

    return float4(color, 1.0);
}