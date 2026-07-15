cbuffer MatrixBuffer : register(b0)
{
    float4x4 world;
    float4x4 view;
    float4x4 proj;
};

struct VS_IN
{
    float3 pos : POSITION;
    float3 color : COLOR;
};

struct PS_IN
{
    float4 pos : SV_POSITION;
    float3 color : COLOR;
};

PS_IN main(VS_IN input)
{
    PS_IN output;

    float4 wpos = mul(float4(input.pos, 1.0f), world);
    float4 vpos = mul(wpos, view);
    output.pos = mul(vpos, proj);

    output.color = input.color;
    return output;
}
