cbuffer MatrixBuffer : register(b0)
{
    float4x4 world;
    float4x4 view;
    float4x4 proj;
};

struct VS_IN
{
    float3 pos : POSITION;
    float2 uv : TEXCOORD0;
};

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

PS_IN main(VS_IN input)
{
    PS_IN output;
    float4 wpos = mul(float4(input.pos, 1.0f), world);
    float4 vpos = mul(wpos, view);
    output.pos = mul(vpos, proj);
    output.uv = input.uv;
    return output;
}