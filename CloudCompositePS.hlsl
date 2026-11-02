// CloudCompositePS.hlsl
// 縮小した解像度(1/2か1/4)で描いた雲(VolumeCloudPS)をシーンへ重ねる。
// 雲テクスチャは rgb = 雲が足す光、a = シーンが透けて見える割合 なので、
// ブレンドを Src * 1 + Dest * SrcAlpha にしておけば、ここでは混ぜた結果を返すだけでよい。
//
// 単純に引き伸ばすと、機体の輪郭で「機体の手前までの薄い霧」と「背景までの濃い霧」が
// ブロック単位で混ざり、機体や弾がギザギザに見える。
// そこで周囲4つの縮小ピクセルのうち、このピクセルと奥行きが近いものほど重く混ぜる。
//
// 全画面パス。FullscreenVS.hlsl と対で使う。
// ビルド出力: CloudCompositePS.cso (エントリ: main / プロファイル: ps_5_0)

Texture2D        g_Cloud      : register(t0); // 縮小した雲
Texture2D<float> g_CloudDepth : register(t1); // 縮小ピクセルごとに担当した奥行き(カメラ前方の距離)
Texture2D<float> g_Depth      : register(t2); // シーンの深度(フル解像度)

cbuffer CloudCompositeCB : register(b0)
{
    float  projA;        // 射影行列の _33。深度バッファの値を距離へ戻す
    float  projB;        // 射影行列の _43
    float2 lowResSize;   // 縮小した雲テクスチャのピクセル数
};

struct PSInput
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

// 深度バッファの値 → カメラ前方の距離。何もない所はVolumeCloudPSと同じ遠い値にする
float LinearZ(float d)
{
    return (d < 1.0) ? projB / (d - projA) : 1.0e6;
}

float4 main(PSInput input) : SV_TARGET
{
    float fullZ = LinearZ(g_Depth.Load(int3(int2(input.pos.xy), 0)));

    // バイリニアと同じ4点と重みを自前で求める
    float2 p  = input.uv * lowResSize - 0.5;
    int2   i0 = int2(floor(p));
    float2 f  = p - i0;
    int2   maxI = int2(lowResSize) - 1;

    int2 offsets[4] = { int2(0, 0), int2(1, 0), int2(0, 1), int2(1, 1) };
    float bilinear[4] = { (1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y),
                          (1.0 - f.x) * f.y,         f.x * f.y };

    float4 sum = 0.0;
    float  weightSum = 0.0;

    [unroll]
    for (int k = 0; k < 4; k++)
    {
        int2  c = clamp(i0 + offsets[k], int2(0, 0), maxI);
        float z = g_CloudDepth.Load(int3(c, 0));

        // 奥行きの差を、近い方の距離に対する割合で測る。
        // 差がほぼ無い所(空や雲の真ん中)では普通のバイリニアになり、
        // 輪郭では奥行きの合う側だけがほぼ全ての重みを持つ
        float diff = abs(z - fullZ) / max(min(z, fullZ), 0.1);
        float w = bilinear[k] / (0.001 + diff);

        sum += g_Cloud.Load(int3(c, 0)) * w;
        weightSum += w;
    }

    return sum / max(weightSum, 0.000001);
}
