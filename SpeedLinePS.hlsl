cbuffer SpeedLineBuffer : register(b0)
{
    float intensity;
    float time;
    float aspect;
    float padding;
};

float hash(float n)
{
    return frac(sin(n) * 43758.5453123);
}

float4 main(float4 pos : SV_POSITION, float2 uv : TEXCOORD0) : SV_TARGET
{
    float2 center = float2(0.5, 0.5);
    float2 d = uv - center;
    d.x *= aspect;

    float dist = length(d);
    float angle = atan2(d.y, d.x);

    const float lineCount = 72.0;
    float seg = angle / (2.0 * 3.14159265) * lineCount;
    float lineId = floor(seg);
    float lineFrac = frac(seg);

    float rnd = hash(lineId);
    float speed = 2.5 + rnd * 2.0;

    // 外側へ流れる縞（時間で移動）
    float streak = frac(dist * 4.0 - time * speed + rnd * 10.0);

    float lineWidth = 0.05 + rnd * 0.05;
    float lineMask = smoothstep(lineWidth, 0.0, abs(lineFrac - 0.5));

    // 画面中心付近は薄く、外周に向かって強く（周辺視野が流れる感じ）
    float edgeFade = smoothstep(0.10, 0.35, dist) * (1.0 - smoothstep(0.55, 0.85, dist));

    float alpha = lineMask * edgeFade * intensity;
    return float4(1.0, 1.0, 1.0, alpha * 0.7);
}