// RadialBlurVS.hlsl
// Generates a full-screen triangle without a vertex buffer.
// Used for the radial blur pass applied to the speed line render target.
// Build output: RadialBlurVS.cso (entry point: main / profile: vs_5_0)

struct PSInput
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

PSInput main(uint id : SV_VertexID)
{
    PSInput o;
    o.uv = float2((id << 1) & 2, id & 2);
    o.pos = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return o;
}
