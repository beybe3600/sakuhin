// SpeedBlurPS.hlsl
// HDRのシーンをバックバッファへ移す最終パス。
// 1. ダッシュ中の疾走感。画面中央(自機)は鮮明なまま、外周ほどシーンを
//    放射状に外へ引き伸ばす、いわゆるズームブラー。
// 2. ブルーム(BloomDownPS/BloomUpPSで作った光のにじみ)を混ぜる。
// 3. トーンマッピングで1.0を超える明るさを表示できる範囲へ収める。
//
// 以前の集中線(SpeedLinePS)は背景と無関係な白い霞を「描いて」いたが、
// ここでは背景の雲や海面のハイライトそのものを外へ流すことで速度感を出す。
// そのため海の上では青白く、雲の上では白くなり、シーンに馴染む。
//
// 全画面パス。FullscreenVS.hlsl と対で使う。
// ビルド出力: SpeedBlurPS.cso (エントリ: main / プロファイル: ps_5_0)

Texture2D    g_Scene   : register(t0);
Texture2D    g_Bloom   : register(t1);
SamplerState g_Sampler : register(s0);

cbuffer SpeedBlurCB : register(b0)
{
    float2 g_Center;      // 自機のスクリーンUV。流れの中心
    float  g_Aspect;      // width / height。減衰を円形にするため
    float  g_Intensity;   // 0=オフ, 1=ブースト最大

    float  g_InnerRadius; // ここまでは完全に鮮明(自機の保護半径)
    float  g_OuterRadius; // ここで全開。以遠は全開のまま
    float  g_Strength;    // 流れる長さ。中心からの距離に対する割合
    float  g_Streakiness; // 0=霞のようにぼける, 1=明るい筋として残る

    float  g_BloomStrength; // lerp(scene, bloom, この値)
    float  g_BloomScale;    // ブルームは全段の和なので段数で割る
    float  g_Exposure;      // トーンマッピング前に掛ける露出
    float  g_ShoulderStart; // これ以下はそのまま。超えた明るさを1.0へ滑らかに寄せる
};

struct PSInput
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

float3 SpeedBlur(float2 uv)
{
    float2 toPixel = uv - g_Center;
    float2 circ = float2(toPixel.x * g_Aspect, toPixel.y);
    float  dist = length(circ);

    // 中心(自機)を守り、外へ行くほど強くする。
    // 中心が最大だった頃とは smoothstep の向きが逆になっている点に注意。
    float w = smoothstep(g_InnerRadius, g_OuterRadius, dist) * g_Intensity;
    // 途中でreturnすると[unroll]のループと組み合わさって未初期化の警告が出るので、出口を1つにする
    float3 result = g_Scene.Sample(g_Sampler, uv).rgb;
    if (w > 0.001)
    {
        // タップを中心側へ寄せて拾う。toPixel に比例させているので外周ほど
        // 移動量が大きくなり、景色が中心から外へ吹き飛んでいくように見える。
        const int N = 16;
        float reach = g_Strength * w;

        float3 sum = 0.0;
        float  wsum = 0.0;
        float3 peak = 0.0;

        [unroll]
        for (int i = 0; i < N; i++)
        {
            float s = 1.0 - reach * ((float)i / N);
            float3 c = g_Scene.Sample(g_Sampler, g_Center + toPixel * s).rgb;

            float k = 1.0 - (float)i / N;   // 手前のタップほど濃く。尾の減衰もこれが決める
            sum  += c * k;
            wsum += k;
            peak  = max(peak, c * k);
        }

        // 平均だけだと空と雲が溶けて一様な白い霞になる(旧集中線と同じ見え方)。
        // 明るいタップを拾った peak を混ぜると、雲が芯を保ったまま外へ尾を引く。
        result = lerp(sum / wsum, peak, g_Streakiness);
    }
    return result;
}

// 肩より下は入力をそのまま出す(以前のUNORMと同じ見た目)。
// 上は1.0へ近づく指数カーブ。肩の位置で傾きが1なので継ぎ目が出ない。
// チャンネルごとに掛けるので、とても明るいオレンジは白へ飛ぶ(芯が白くなる)
float3 ToneMap(float3 c)
{
    c = max(c * g_Exposure, 0.0);   // 浮動小数は負の値も残すので、UNORMと同じく0で止める
    float s = g_ShoulderStart;
    float r = 1.0 - s;
    float3 compressed = s + r * (1.0 - exp(-max(c - s, 0.0) / r));
    return lerp(c, compressed, step(s, c));
}

float4 main(PSInput input) : SV_TARGET
{
    float3 col = SpeedBlur(input.uv);
    float3 b = g_Bloom.Sample(g_Sampler, input.uv).rgb * g_BloomScale;
    col = lerp(col, b, g_BloomStrength);
    return float4(ToneMap(col), 1.0);
}
