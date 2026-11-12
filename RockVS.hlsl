// 海上の岩を描く頂点シェーダー。
// VertexShader_Textured.hlslと同じ変換に、霧の距離を測るためのワールド座標の出力を足したもの。
// 入力は同じ(位置 + UV)なので、入力レイアウトはモデルと共用する。

cbuffer MatrixBuffer : register(b0)
{
    float4x4 world;
    float4x4 view;
    float4x4 proj;
};

struct VS_IN
{
    float3 pos : POSITION;
    float2 uv  : TEXCOORD0;
};

struct PS_IN
{
    float4 pos      : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
};

PS_IN main(VS_IN input)
{
    PS_IN output;
    float4 wpos = mul(float4(input.pos, 1.0f), world);
    output.pos = mul(mul(wpos, view), proj);
    output.uv = input.uv;
    output.worldPos = wpos.xyz;
    return output;
}
