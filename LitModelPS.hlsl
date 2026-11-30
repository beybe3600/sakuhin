// 太陽光で照らすモデル(自機)のピクセルシェーダー。
// テクスチャの色に、太陽の拡散光・空と海からの環境光(半球ライティング)・ツヤを足す。
// 太陽の向きは空(SkyPS)と同じなので、見えている太陽の方から光が当たる。

cbuffer ModelLightBuffer : register(b3)   // b2は霧(SceneFog.hlsli)が使っている
{
    float3 sunDirection;     // 太陽へ向かうベクトル(正規化済み)
    float  sunIntensity;
    float3 sunColor;
    float  specularPower;
    float3 skyAmbient;       // 上向きの面に入る空の光
    float  specularStrength;
    float3 groundAmbient;    // 下向きの面に入る海からの照り返し
    float  padding0;
    float3 cameraPos;
    float  padding1;
};

Texture2D    diffuseTexture : register(t0);
SamplerState diffuseSampler : register(s0);

struct PS_IN
{
    float4 pos      : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float3 normal   : TEXCOORD1;
    float3 worldPos : TEXCOORD2;
};

float4 main(PS_IN input) : SV_TARGET
{
    float4 tex = diffuseTexture.Sample(diffuseSampler, input.uv);

    // 法線が無い頂点(長さ0)は上向きとして扱う
    float3 N = input.normal;
    N = dot(N, N) > 1e-8 ? normalize(N) : float3(0.0, 1.0, 0.0);
    float3 L = sunDirection;
    float3 V = normalize(cameraPos - input.worldPos);

    float ndl = saturate(dot(N, L));
    float3 ambient = lerp(groundAmbient, skyAmbient, N.y * 0.5 + 0.5);
    float3 diffuse = sunColor * sunIntensity * ndl;

    // 日なたの面だけにツヤを乗せる
    float3 H = normalize(L + V);
    float spec = pow(saturate(dot(N, H)), specularPower) * specularStrength * step(0.0001, ndl);

    return float4(tex.rgb * (ambient + diffuse) + sunColor * spec, tex.a);
}
