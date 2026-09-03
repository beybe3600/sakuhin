// SpeedLinePS.hlsl
// 画面端だけに薄くかかる、衝撃波風の疾走感エフェクト。
//
// 以前は72本の細い放射線を描いてから全画面ラジアルブラーで滲ませていたが、
// 「線が出てから滲む」独特の見た目になっていた。
// ここでは最初から低周波の柔らかい霞として描くので、ブラーのパスが要らない。
cbuffer SpeedLineBuffer : register(b0)
{
    float intensity;  // ブーストのフェードで0～1
    float time;
    float aspect;
    float edgeStart;  // これより内側には出ない
    float edgeEnd;    // ここで最大の濃さ
    float flowSpeed;  // 外へ流れる速さ
    float strength;   // 全体の濃さ
    float padding;
};

float4 main(float4 pos : SV_POSITION, float2 uv : TEXCOORD0) : SV_TARGET
{
    float2 d = uv - 0.5;
    d.x *= aspect;

    float dist = length(d);
    float angle = atan2(d.y, d.x);

    // 画面端だけに出す。中央付近は完全にゼロなので視界を邪魔しない
    float edge = smoothstep(edgeStart, edgeEnd, dist);
    edge *= edge; // さらに外周へ寄せる

    // 角度方向に低周波のうねりを重ね、太く柔らかい筋にする。
    // 高周波の縞にしないことで、輪郭のない霞になる。
    float wave = sin(angle * 6.0 + time * 0.9)
               + sin(angle * 11.0 - time * 1.3) * 0.6
               + sin(angle * 19.0 + time * 2.1) * 0.35;

    float streak = saturate(wave * 0.35 + 0.5);
    streak *= streak;

    // 外向きに流れる薄い帯。これが「抜けていく」感覚になる
    float flow = frac(dist * 1.6 - time * flowSpeed);
    float band = smoothstep(0.0, 0.35, flow) * smoothstep(1.0, 0.55, flow);

    // 衝撃波らしく、わずかに青みを帯びた白
    float3 col = lerp(float3(0.70, 0.82, 1.0), float3(1.0, 1.0, 1.0), streak);

    return float4(col, edge * streak * band * intensity * strength);
}
