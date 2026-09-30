// FullscreenVS.hlsl
// Builds a screen-covering triangle from SV_VertexID alone, with no vertex
// or index buffer bound. Call Draw(3, 0) after setting a null input layout.
// Shared by every full-screen post pass (currently SpeedBlurPS).
// uv is 0..1 across the screen, with uv.y = 0 at the top.
// Build output: FullscreenVS.cso (entry point: main / profile: vs_5_0)

struct VSOut
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

VSOut main(uint id : SV_VertexID)
{
    VSOut o;
    o.uv = float2((id << 1) & 2, id & 2);
    o.pos = float4(o.uv.x * 2.0f - 1.0f, 1.0f - o.uv.y * 2.0f, 0.0f, 1.0f);
    return o;
}
