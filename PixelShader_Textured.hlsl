struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

Texture2D diffuseTexture : register(t0);
SamplerState diffuseSampler : register(s0);

float4 main(PS_IN input) : SV_TARGET
{
    return diffuseTexture.Sample(diffuseSampler, input.uv);
}