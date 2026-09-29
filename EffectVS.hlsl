// エフェクト用パーティクルの頂点シェーダー。
// 頂点バッファは持たず、インスタンス1つ(粒1つ)につきSV_VertexIDの0〜5で四角形を組み立てる。
// これで粒が何百個あってもDrawInstancedを1回呼ぶだけで描ける。
cbuffer EffectCB : register(b0)
{
    float4x4 viewProj;
    float3   camPos;   float pad0;
    float3   camRight; float pad1;
    float3   camUp;    float pad2;
};

struct VS_IN
{
    float4 posSize : TEXCOORD0;  // xyz=中心, w=半径
    float4 color   : TEXCOORD1;  // CPUで寿命に合わせて補間済み
    float4 stretch : TEXCOORD2;  // xyz=引き伸ばす向き(正規化済み), w=伸ばす長さ。0なら普通のビルボード
    float4 params  : TEXCOORD3;  // x=形, y=乱数の種, z=寿命の進み具合0〜1, w=回転(rad)
    uint   vid     : SV_VertexID;
};

struct PS_IN
{
    float4 pos    : SV_POSITION;
    float4 color  : COLOR0;
    float2 uv     : TEXCOORD0;  // 四角形の中で-1〜1
    float3 params : TEXCOORD1;  // x=形, y=乱数の種, z=寿命の進み具合
};

static const float2 corners[6] =
{
    float2(-1.0f, -1.0f), float2(-1.0f,  1.0f), float2( 1.0f,  1.0f),
    float2(-1.0f, -1.0f), float2( 1.0f,  1.0f), float2( 1.0f, -1.0f)
};

PS_IN main(VS_IN input)
{
    const float2 c = corners[input.vid];
    const float3 center = input.posSize.xyz;
    const float  size = input.posSize.w;

    // 普通のビルボード。回転はカメラの右・上の軸の中で回す
    float s, co;
    sincos(input.params.w, s, co);
    float3 axisX = camRight * co + camUp * s;
    float3 axisY = -camRight * s + camUp * co;
    float halfX = size;
    float halfY = size;

    // 火花は速度の向きに沿って細長く伸ばす。
    // 縦軸=速度、横軸=速度と視線の両方に直交する向き。速度が視線とほぼ平行なら普通のビルボードのまま
    if (input.stretch.w > 0.0f)
    {
        const float3 toCam = normalize(camPos - center);
        const float3 side = cross(input.stretch.xyz, toCam);
        const float sideLen = length(side);
        if (sideLen > 0.001f)
        {
            axisX = side / sideLen;
            axisY = input.stretch.xyz;
            halfY = size + input.stretch.w;
        }
    }

    const float3 worldPos = center + axisX * (c.x * halfX) + axisY * (c.y * halfY);

    PS_IN output;
    output.pos = mul(float4(worldPos, 1.0f), viewProj);
    output.color = input.color;
    output.uv = c;
    output.params = input.params.xyz;
    return output;
}
