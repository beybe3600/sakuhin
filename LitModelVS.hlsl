// 太陽光で照らすモデル(自機)の頂点シェーダー。
// VertexShader_Textured.hlslと同じ変換に、陰影の計算に使う法線とワールド座標の出力を足したもの。

cbuffer MatrixBuffer : register(b0)
{
    float4x4 world;
    float4x4 view;
    float4x4 proj;
};

struct VS_IN
{
    float3 pos    : POSITION;
    float2 uv     : TEXCOORD0;
    float3 normal : NORMAL;
};

struct PS_IN
{
    float4 pos      : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float3 normal   : TEXCOORD1;
    float3 worldPos : TEXCOORD2;
};

PS_IN main(VS_IN input)
{
    PS_IN output;
    float4 wpos = mul(float4(input.pos, 1.0f), world);
    output.pos = mul(mul(wpos, view), proj);
    output.uv = input.uv;
    // 自機の倍率は3軸とも同じなので、worldの回転部分で法線を回してよい
    output.normal = mul(input.normal, (float3x3)world);
    output.worldPos = wpos.xyz;
    return output;
}
