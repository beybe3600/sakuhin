cbuffer CloudBuffer : register(b0)
{
    float coverage;
    float scale;
    float softness;
    float layerAlpha;
    float offsetX;
    float offsetY;
    float padding1;
    float padding2;
};

struct PSInput
{
    float4 pos : SV_POSITION;
    float2 tex : TEXCOORD0;
};

float hash(float2 p)
{
    p = frac(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return frac(p.x * p.y);
}

float valueNoise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * (3.0 - 2.0 * f);

    float a = hash(i);
    float b = hash(i + float2(1, 0));
    float c = hash(i + float2(0, 1));
    float d = hash(i + float2(1, 1));

    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float fbm(float2 p)
{
    float value = 0.0;
    float amplitude = 0.5;
    for (int i = 0; i < 5; i++)
    {
        value += amplitude * valueNoise(p);
        p *= 2.0;
        amplitude *= 0.5;
    }
    return value;
}

float4 main(PSInput input) : SV_TARGET
{
    float2 uv = input.tex * scale + float2(offsetX, offsetY); // šƒŒƒCƒ„[‚²‚Æ‚É‚¸‚ç‚·

    float n = fbm(uv);

    float density = smoothstep(1.0 - coverage - softness, 1.0 - coverage + softness, n);
    density *= layerAlpha; // šƒŒƒCƒ„[‚Ì”Z‚³‚ð”½‰f

    float3 cloudColor = float3(1.0, 1.0, 1.0);
    return float4(cloudColor, density);
}