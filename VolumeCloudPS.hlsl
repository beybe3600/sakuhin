// VolumeCloudPS.hlsl
// 厚みのある雲をレイマーチで描く。
// 雲は「ワールドの高度 cloudBottom～cloudTop の間に広がる層」として持ち、
// 画面の各ピクセルから視線を飛ばして、その層の中を少しずつ進みながら濃さと光を積み上げる。
//
// 雲の位置はワールド座標で決まるので、飛べば雲は後ろへ流れ、上昇すれば雲に突っ込める。
// 結果は画面の半分の解像度のテクスチャへ書き、CloudCompositePS.hlsl でシーンに重ねる。
//
// 全画面パス。FullscreenVS.hlsl と対で使う。
// ビルド出力: VolumeCloudPS.cso (エントリ: main / プロファイル: ps_5_0)

Texture2D<float> g_Depth     : register(t0); // シーンの深度(フル解像度)。機体の奥の雲を描かないために使う
Texture3D<float> g_ShapeNoise  : register(t1); // 雲の大まかな形(Perlin-Worley)
Texture3D<float> g_DetailNoise : register(t2); // 縁を削る細かいノイズ(Worley)
SamplerState     g_NoiseSampler : register(s0); // WRAP。ワールド座標がいくら大きくても繰り返して読める

cbuffer VolumeCloudCB : register(b0)
{
    float4x4 invViewProj;    // スクリーン → ワールド。視線の向きを復元する

    float3 cameraPos;
    float  time;

    float3 cameraForward;    // 深度(カメラ前方の距離)を視線上の距離へ直すのに使う
    float  projA;            // 射影行列の _33。深度バッファの値を距離へ戻す

    float3 sunDirection;     // 太陽へ向かうベクトル(正規化済み)
    float  projB;            // 射影行列の _43

    float  cloudBottom;      // 雲の層の下端(ワールドY)
    float  cloudTop;         // 雲の層の上端(ワールドY)
    float  coverage;         // 雲の量 0(快晴)～1(曇天)
    float  extinction;       // 濃さ。1ワールド長あたりの減衰率

    float  shapeScale;       // 1/雲の塊の大きさ
    float  detailScale;      // 1/縁を削るノイズの大きさ
    float  weatherScale;     // 1/「雲の多い地域・少ない地域」の大きさ
    float  erosion;          // 縁を削る強さ

    float2 wind;             // 雲が流れる速度(ワールド長/秒)
    float  maxDistance;      // これより先の雲は描かない
    float  fogDistance;      // 遠くの雲を地平線の色へ溶かす距離

    float  nearFadeStart;    // カメラのすぐ近くの雲を薄くする範囲。雲の中で視界がゼロにならないように
    float  nearFadeEnd;
    float  forwardScatter;   // 太陽の方向を見たときに雲の縁が光る強さ(0～0.9)
    float  ambientStrength;  // 空からの環境光の強さ

    float3 sunColor;
    float  primarySteps;     // 視線方向のサンプル数

    float3 horizonColor;     // 遠くの雲が溶けていく色。空・海と同じ色を渡す
    float  lightSteps;       // 太陽方向のサンプル数

    float3 zenithColor;      // 雲の上面に当たる環境光の色
    float  weatherAmount;    // 地域ごとの雲の量のばらつき

    float2 depthSize;        // 深度バッファのピクセル数
    float  lightStepLength;  // 太陽方向に進む1歩目の長さ
    float  emptySkipStride;  // 雲のない所を進む歩幅(通常の何倍か)。1で大股を使わない

    float  resolutionScale;  // 雲を画面の何分の1の解像度で描いているか(2か4)。深度を読む位置の換算に使う
    float3 padding0;
};

// 自機が雲を掘る形。点の列はGameSceneが記録し、描画のたびに渡してくる
cbuffer CloudCarveCB : register(b1)
{
    float4 trail[64];        // 自機が通った点。xyz = 位置、w = 記録したtime。古い順で、最後の1点は今の自機の位置
    float3 sightStart;       // 視線確保のカプセル(カメラ → 自機)
    float  sightStrength;    // 0で無効、1で全開
    float3 sightEnd;
    float  trailCount;       // trailに入っている点の数
    float  trailRadius;      // 航跡のトンネルの半径
    float  sightRadius;      // 視線確保の半径
    float  recoverTime;      // 雲が元に戻るまでの秒数
    float  carveEdgeNoise;   // 穴の縁をちぎれたように揺らす量
};

struct PSInput
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

float Remap(float v, float lo, float hi, float newLo, float newHi)
{
    return newLo + (v - lo) * (newHi - newLo) / max(hi - lo, 0.0001);
}

// 高さによる雲の形。底は平たく、上へ向かってなだらかに丸める(積雲の形)
float HeightProfile(float h)
{
    return smoothstep(0.0, 0.12, h) * smoothstep(1.0, 0.55, h);
}

// その点の雲の濃さ。detailがfalseのときは縁を削らず、太陽方向の影計算を安く済ませる
float SampleDensity(float3 p, bool detail)
{
    // 出口を1つにしておく。ループ内から呼ぶ関数で途中returnすると、fxcが未初期化の誤警告を出す。
    // 縁を削る前までの式はRenderer::CloudDensityCpuにも同じものがある(雲の中にいるかの判定用)。
    // 片方を変えたらもう片方も合わせること
    float shape = 0.0;
    float h = (p.y - cloudBottom) / (cloudTop - cloudBottom);
    if (h > 0.0 && h < 1.0)
    {
        // 地域ごとの雲の量。形のノイズを、ずっと大きなスケールで平面的に読み直して作る
        float weather = g_ShapeNoise.SampleLevel(g_NoiseSampler, float3(p.xz * weatherScale, 0.37), 0);
        float localCoverage = saturate(coverage + (weather - 0.5) * weatherAmount);

        float3 windOffset = float3(wind.x, 0.0, wind.y) * time;
        float  base = g_ShapeNoise.SampleLevel(g_NoiseSampler, (p + windOffset) * shapeScale, 0);

        // coverageを閾値にして、濃いところだけを雲として残す
        shape = saturate(Remap(base * HeightProfile(h), 1.0 - localCoverage, 1.0, 0.0, 1.0));

        // 縁だけを細かいノイズで削る。雲の芯はほとんど削れないので形は崩れない
        if (shape > 0.0 && detail)
        {
            float d = g_DetailNoise.SampleLevel(g_NoiseSampler, (p + windOffset * 1.5) * detailScale, 0);
            shape = saturate(Remap(shape, d * erosion, 1.0, 0.0, 1.0));
        }
    }
    return shape;
}

// 太陽の方向へ少しずつ進んで、その点にどれだけ光が届くか(0～1)を求める
float SunTransmittance(float3 p)
{
    float od = 0.0;
    float stepLen = lightStepLength;
    for (int i = 0; i < (int)lightSteps; i++)
    {
        p += sunDirection * stepLen;
        od += SampleDensity(p, false) * extinction * stepLen;
        stepLen *= 1.6; // 遠くほど粗くてよい。少ない回数で雲の奥まで届かせる
    }
    return exp(-od);
}

// Henyey-Greenstein。等方散乱で1になるように4πを掛けた形
float HG(float cosTheta, float g)
{
    float g2 = g * g;
    return (1.0 - g2) / pow(max(1.0 + g2 - 2.0 * g * cosTheta, 0.0001), 1.5);
}

// 毎フレーム同じ模様になるディザ。サンプル位置をピクセルごとにずらして縞模様を消す
float InterleavedGradientNoise(float2 px)
{
    return frac(52.9829189 * frac(dot(px, float2(0.06711056, 0.00583715))));
}

// ---- 自機が掘る穴 ----

// 記録した点を、雲と一緒に風で流した位置。流さないと雲だけが動いて穴がその場に残る
float3 TrailPos(int i)
{
    return trail[i].xyz + float3(wind.x, 0.0, wind.y) * (time - trail[i].w);
}

// 古い点ほど穴を小さくして、雲が戻ってくるようにする
float TrailRadius(int i)
{
    float age = time - trail[i].w;
    return trailRadius * (1.0 - smoothstep(recoverTime * 0.4, recoverTime, age));
}

// 点と線分の距離。hには線分上のどこが一番近いか(0～1)が入る
float DistToSegment(float3 p, float3 a, float3 b, out float h)
{
    float3 ab = b - a;
    h = saturate(dot(p - a, ab) / max(dot(ab, ab), 0.0001));
    return length(p - (a + ab * h));
}

// 線分同士の最短距離。視線の近くを通る穴だけを先に選ぶのに使う
float SegmentSegmentDist(float3 p1, float3 q1, float3 p2, float3 q2)
{
    float3 d1 = q1 - p1;
    float3 d2 = q2 - p2;
    float3 r  = p1 - p2;
    float a = dot(d1, d1);
    float e = dot(d2, d2);
    float f = dot(d2, r);
    float c = dot(d1, r);
    float b = dot(d1, d2);
    float denom = a * e - b * b;

    float s = (denom > 0.0001) ? saturate((b * f - c * e) / denom) : 0.0;
    float t = (f + b * s) / max(e, 0.0001);
    if (t < 0.0)      { t = 0.0; s = saturate(-c / max(a, 0.0001)); }
    else if (t > 1.0) { t = 1.0; s = saturate((b - c) / max(a, 0.0001)); }
    return length((p1 + d1 * s) - (p2 + d2 * t));
}

// 穴の縁をノイズで揺らしたうえで、その点の雲をどれだけ残すか(0で消える、1でそのまま)
float CarveShape(float d, float r, float edge)
{
    float rr = r * (1.0 + (edge - 0.5) * carveEdgeNoise);
    return smoothstep(rr * 0.6, rr, d);
}

// mask0/mask1は、この視線の近くを通る航跡の区間(ビットi = 点iと点i+1の間)
float CarveKeep(float3 p, uint mask0, uint mask1, bool sightHit)
{
    float edge = g_DetailNoise.SampleLevel(g_NoiseSampler, p * detailScale * 2.0, 0);
    float keep = 1.0;
    float h;

    [loop]
    while (mask0 != 0)
    {
        int i = (int)firstbitlow(mask0);
        mask0 &= mask0 - 1;
        float d = DistToSegment(p, TrailPos(i), TrailPos(i + 1), h);
        keep = min(keep, CarveShape(d, lerp(TrailRadius(i), TrailRadius(i + 1), h), edge));
    }
    [loop]
    while (mask1 != 0)
    {
        int i = 32 + (int)firstbitlow(mask1);
        mask1 &= mask1 - 1;
        float d = DistToSegment(p, TrailPos(i), TrailPos(i + 1), h);
        keep = min(keep, CarveShape(d, lerp(TrailRadius(i), TrailRadius(i + 1), h), edge));
    }

    if (sightHit)
    {
        float d = DistToSegment(p, sightStart, sightEnd, h);
        keep = min(keep, lerp(1.0, CarveShape(d, sightRadius, edge), sightStrength));
    }
    return keep;
}

struct PSOutput
{
    float4 cloud : SV_Target0; // rgb = 雲が足す光、a = 奥(シーン)がどれだけ透けて見えるか
    float  viewZ : SV_Target1; // このピクセルが担当した奥行き(カメラ前方の距離)。合成で輪郭を見分けるのに使う
};

PSOutput main(PSInput input)
{
    PSOutput output;
    // ---- 1. 視線を作る ----
    float2 ndc = float2(input.uv.x * 2.0 - 1.0, 1.0 - input.uv.y * 2.0);
    float4 farPoint = mul(float4(ndc, 1.0, 1.0), invViewProj);
    float3 rayDir = normalize(farPoint.xyz / farPoint.w - cameraPos);

    // ---- 2. 雲の層との交差区間 ----
    float tNear, tFar;
    if (abs(rayDir.y) < 0.00001)
    {
        bool inside = cameraPos.y > cloudBottom && cameraPos.y < cloudTop;
        tNear = 0.0;
        tFar = inside ? maxDistance : -1.0;
    }
    else
    {
        float t0 = (cloudBottom - cameraPos.y) / rayDir.y;
        float t1 = (cloudTop    - cameraPos.y) / rayDir.y;
        tNear = max(min(t0, t1), 0.0);
        tFar  = min(max(t0, t1), maxDistance);
    }

    // ---- 3. 機体などの手前で打ち切る ----
    // 縮小して描いているので、対応するブロック(2x2か4x4)の四隅のうち一番手前の深度を使う。
    // 奥側を使うと、機体の輪郭に雲がにじみ出る
    int  scale = (int)resolutionScale;
    int  last = scale - 1;
    int2 fullPx = int2(input.pos.xy) * scale;
    int2 maxPx = int2(depthSize) - 1;
    float d = min(min(g_Depth.Load(int3(min(fullPx,                    maxPx), 0)),
                      g_Depth.Load(int3(min(fullPx + int2(last, 0),    maxPx), 0))),
                  min(g_Depth.Load(int3(min(fullPx + int2(0, last),    maxPx), 0)),
                      g_Depth.Load(int3(min(fullPx + int2(last, last), maxPx), 0))));
    // 何もない(空・海だけの)所は、とても遠い値にしておく。CloudCompositePSも同じ値を使う
    output.viewZ = 1.0e6;
    if (d < 1.0)
    {
        // 深度バッファの値 → カメラ前方の距離 → 視線上の距離
        float viewZ = projB / (d - projA);
        output.viewZ = viewZ;
        tFar = min(tFar, viewZ / max(dot(rayDir, cameraForward), 0.0001));
    }

    if (tFar <= tNear)
    {
        output.cloud = float4(0.0, 0.0, 0.0, 1.0);
        return output;
    }

    // ---- 自機が掘った穴のうち、この視線の近くを通るものだけ選ぶ ----
    // サンプルごとに全区間を調べると重いので、ピクセルごとにここで1回だけ絞り込む
    float3 rayA = cameraPos + rayDir * tNear;
    float3 rayB = cameraPos + rayDir * tFar;
    float  edgeMargin = 1.0 + carveEdgeNoise * 0.5;
    uint carveMask0 = 0;
    uint carveMask1 = 0;
    int segCount = (int)trailCount - 1;

    [loop]
    for (int seg = 0; seg < segCount; seg++)
    {
        float r = max(TrailRadius(seg), TrailRadius(seg + 1)) * edgeMargin;
        if (r > 0.0 && SegmentSegmentDist(rayA, rayB, TrailPos(seg), TrailPos(seg + 1)) < r)
        {
            if (seg < 32) carveMask0 |= 1u << seg;
            else          carveMask1 |= 1u << (seg - 32);
        }
    }
    bool sightHit = sightStrength > 0.0 &&
                    SegmentSegmentDist(rayA, rayB, sightStart, sightEnd) < sightRadius * edgeMargin;
    bool anyCarve = (carveMask0 | carveMask1) != 0 || sightHit;

    // ---- 4. レイマーチ ----
    // 区間が長いとき(雲の中から水平に見たときなど)は、手前を細かく奥を粗く刻む。
    // uは区間の中の進み具合(0～1)で、実際の距離tへはlerp(u, u*u, curve)で直す
    float segLen = tFar - tNear;
    float curve = saturate(segLen / 400.0);
    float jitter = InterleavedGradientNoise(input.pos.xy);
    int   steps = (int)primarySteps;

    float cosTheta = dot(rayDir, sunDirection);
    float phase = lerp(HG(cosTheta, -0.2), HG(cosTheta, forwardScatter), 0.5);

    float3 scattered = 0.0;
    float  transmittance = 1.0;
    float  prevT = tNear;

    // 雲のない所は大股で進み、雲に当たったら1歩戻って細かく刻み直す。
    // 大股の間は縁を削らない軽い判定だけを使う。削ると雲は小さくなる一方なので、
    // この判定で0なら本当に雲はなく、取りこぼしは大股より細い雲だけになる
    const float du = 1.0 / steps;
    const float coarseDu = du * max(emptySkipStride, 1.0);
    const int   emptyRunToCoarse = 4;   // 雲のないサンプルがこれだけ続いたら大股に戻る
    bool  coarse = emptySkipStride > 1.0;
    int   emptyRun = 0;
    float u = jitter * du;
    float lastEmptyU = u - du;          // 最後に「雲がない」と確かめた位置。大股から戻る先

    // 大股から戻る分だけ反復が増えるので、上限は2倍にしておく
    [loop]
    for (int iter = 0; iter < steps * 2 && u < 1.0; iter++)
    {
        float t = tNear + segLen * lerp(u, u * u, curve);
        float3 p = cameraPos + rayDir * t;

        if (coarse)
        {
            if (SampleDensity(p, false) <= 0.0)
            {
                lastEmptyU = u;
                prevT = t;
                u += coarseDu;
                continue;
            }
            // 雲に入った。最後に空だった点の1歩先から細かく刻み直す。
            // prevTはその空だった点のままなので、次の区間の長さも正しく取れる
            coarse = false;
            emptyRun = 0;
            u = lastEmptyU + du;
            continue;
        }

        float dt = t - prevT;
        prevT = t;
        u += du;

        float density = SampleDensity(p, true);
        if (density <= 0.0)
        {
            if (emptySkipStride > 1.0 && ++emptyRun >= emptyRunToCoarse)
            {
                coarse = true;
                lastEmptyU = u - du;
            }
            continue;
        }
        emptyRun = 0;

        // カメラのすぐ近くと、描画距離の端では薄くする
        density *= smoothstep(nearFadeStart, nearFadeEnd, t);
        density *= saturate((maxDistance - t) / (maxDistance * 0.2));

        // 自機が掘った穴。影(SunTransmittance)には効かせない。
        // トンネルの中が少し暗くなるが、そのほうが計算も軽く、見た目も自然
        if (anyCarve)
        {
            density *= CarveKeep(p, carveMask0, carveMask1, sightHit);
            if (density <= 0.0) continue;
        }

        float h = saturate((p.y - cloudBottom) / (cloudTop - cloudBottom));
        float3 ambient = lerp(horizonColor, zenithColor, h) * ambientStrength * lerp(0.5, 1.0, h);
        float3 light = sunColor * SunTransmittance(p) * phase + ambient;

        // 遠くの雲は空と同じ地平線の色へ溶かす
        light = lerp(light, horizonColor, 1.0 - exp(-t / fogDistance));

        // その区間で光を受け取りつつ、奥から来る光を遮る
        float stepT = exp(-density * extinction * dt);
        scattered += transmittance * light * (1.0 - stepT);
        transmittance *= stepT;

        if (transmittance < 0.01) break;
    }

    output.cloud = float4(scattered, transmittance);
    return output;
}
