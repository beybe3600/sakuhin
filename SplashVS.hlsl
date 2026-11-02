// 水しぶき用の頂点シェーダー。
// 入力はVertexShader_Texturedと同じで、PSで海面より下を捨てるためにワールド座標も渡す。
// (VertexShader_WorldUVはuvをワールド座標で上書きするので使えない)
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
