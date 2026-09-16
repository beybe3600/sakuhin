// 海面をテクスチャなしで描くシェーダー。
// 波の形・法線・光の反射をすべてピクセルシェーダーの中で計算する。
//
// 頂点シェーダーはVertexShader_WorldUV.hlslを共用する。
// 必要なのは「このピクセルがワールドのどこか(worldPos)」だけで、UVは使わない。

// 空と海に共通の設定(カメラ位置・地平線の色・フレネル)
cbuffer BackgroundBuffer : register(b0)
{
    float2 uvScale;
    float2 uvDrift;

    float  detailScale;
    float  detailBlend;
    float  fresnelPower;
    float  fresnelStrength;

    float3 cameraPos;
    float  padding0;

    float3 horizonColor;
    float  padding1;

    float3 baseColor;
    float  padding2;
};

// 波そのものの設定
cbuffer SeaBuffer : register(b1)
{
    float  time;              // 経過秒。これが増えることで波が動く
    float  waveScale;         // 1 / 波長。大きいほど波が細かい
    float  waveHeight;        // 法線の起伏の強さ。波の「高さ」に相当
    float  waveSpeed;         // 波が動く速さ

    float3 sunDirection;      // 太陽へ向かうベクトル
    float  specularPower;     // ギラつきの絞り。大きいほど点に近くなる

    float3 deepColor;         // 波の谷の色
    float  specularIntensity; // ギラつきの強さ

    float3 shallowColor;      // 波の峰の色
    float  foamIntensity;     // 峰に乗せる白波の量

    float  detailFade;        // 遠景でオクターブを落とす速さ
    float  windAngle;         // 風向き(ラジアン)。波はこの向きへ進む
    float  crossAngle;        // 風向きの左右に振る2本の波列の開き角
    float  sharpness;         // 峰の尖り。大きいほど鋭い

    float  warpAmount;        // 直線の波をノイズで歪める量
    float  seaPadding0;
    float  seaPadding1;
    float  seaPadding2;
};

struct PS_IN
{
    float4 pos      : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
};

// ---- 値ノイズ。CloudPS.hlslと同じ作りにして、雲と海の質感をそろえている ----
float seaHash(float2 p)
{
    p = frac(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return frac(p.x * p.y);
}

float seaNoise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * (3.0 - 2.0 * f);   // 補間を滑らかにして格子を目立たなくする

    float a = seaHash(i);
    float b = seaHash(i + float2(1, 0));
    float c = seaHash(i + float2(0, 1));
    float d = seaHash(i + float2(1, 1));

    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

// 1本の波列。dirの向きへ進む平面波を、ノイズで歪めて不規則にする。
//
// 以前は「固定のノイズ模様の位相だけを進める」作りだったため、
// 模様が動かず各セルが脈打つだけで、輪が広がったり縮んだりして見えていた。
// 本物の波は特定の方向へ進むので、位相を「進行方向に沿った距離 - 時間」で作る。
float seaWaveTrain(float2 p, float2 dir, float freq, float t, float sharp)
{
    // tを引くほどdirの向きへ進む。
    // sqrt(freq)は深水波の分散関係(長い波ほど速く進む)の近似。
    // これで細かい波が大きなうねりに追い抜かれていく動きが出る。
    float phase = dot(p, dir) * freq - t * sqrt(freq);

    // 直線のままだと定規で引いた縞になるので、ノイズで位相を歪める(domain warp)。
    // ノイズ自体もゆっくり風下へ流して、歪みの形が固定されないようにする。
    phase += (seaNoise(p * freq * 0.35 + dir * t * 0.05) - 0.5) * warpAmount;

    float w = 1.0 - abs(sin(phase));   // 谷が広く峰が細い形
    return pow(w, sharp);              // sharpが大きいほど峰が鋭く尖る
}

// 複数オクターブを重ねた波の高さ。
// detailは「何オクターブ使うか」で、遠景ほど少なくする。
float seaHeight(float2 p, float t, float detail)
{
    // 風向きの左右にcrossAngleだけ振った2本の波列を作る。
    // 実際の海面は1方向の縞ではなく、複数のうねりが交差して菱形の模様になる。
    float2 wind = float2(cos(windAngle), sin(windAngle));
    float  cs = cos(crossAngle);
    float  sn = sin(crossAngle);
    float2 dirA = float2(wind.x * cs - wind.y * sn,  wind.x * sn + wind.y * cs); // 風向き +θ
    float2 dirB = float2(wind.x * cs + wind.y * sn, -wind.x * sn + wind.y * cs); // 風向き -θ

    // オクターブごとに方向を少しずらして規則性を消す
    const float2x2 rot = float2x2(0.96, -0.28,
                                  0.28,  0.96);

    float amp = 1.0;
    float freq = 1.0;
    float sum = 0.0;
    float norm = 0.0;

    [unroll]
    for (int i = 0; i < 4; i++)
    {
        // detailが3.4なら 1,1,1,0.4 のように、最後のオクターブだけ滑らかに消える。
        // 急に消すと、その境界が輪になって見える。
        float w = saturate(detail - (float)i);

        float h = seaWaveTrain(p, dirA, freq, t, sharpness)
                + seaWaveTrain(p, dirB, freq, t, sharpness);

        sum  += h * 0.5 * amp * w;
        norm += amp * w;

        freq *= 1.9;             // 倍の細かさへ
        amp  *= 0.5;             // 細かい波ほど振幅を落とす
        dirA = mul(rot, dirA);
        dirB = mul(rot, dirB);
    }

    return sum / max(norm, 0.0001);
}

float4 main(PS_IN input) : SV_TARGET
{
    float3 toCamera = cameraPos - input.worldPos;
    float  dist = length(toCamera);
    float3 viewDir = toCamera / max(dist, 0.0001);

    // 遠いほどオクターブを減らす。
    // 減らさないと1ピクセルの中に何十波も入り、ざらついたノイズにしか見えなくなる。
    float detail = clamp(4.0 - dist * detailFade, 1.0, 4.0);

    float2 p = input.worldPos.xz * waveScale;
    float  t = time * waveSpeed;

    // 法線は高さ場の差分から作る(有限差分)。
    // 高さを3点サンプリングして傾きを求め、そこから面の向きを組み立てる。
    // サンプル間隔epsも距離に比例させないと、遠景で差分がノイズになる。
    float eps = max(0.02, dist * waveScale * 0.004);

    float h  = seaHeight(p, t, detail);
    float hx = seaHeight(p + float2(eps, 0.0), t, detail);
    float hz = seaHeight(p + float2(0.0, eps), t, detail);

    // 傾き(h-hx, h-hz)を横成分、epsを上成分に置くと、その方向が法線になる。
    float3 normal = normalize(float3((h - hx) * waveHeight,
                                     eps,
                                     (h - hz) * waveHeight));

    float3 sunDir = normalize(sunDirection);

    // 谷は暗く深い色、峰は明るい色
    float3 color = lerp(deepColor, shallowColor, saturate(h));

    // 太陽の当たり方。真っ黒にはしたくないので0.5?1.0の範囲に収める
    float diffuse = saturate(dot(normal, sunDir)) * 0.5 + 0.5;
    color *= diffuse;

    // 峰の白波。細かい波が見えている近距離だけに出す
    float foam = smoothstep(0.72, 0.95, h) * foamIntensity * saturate(detail - 1.5);
    color = lerp(color, 1.0, saturate(foam));

    // 太陽のギラつき(鏡面反射)。視線と太陽の中間ベクトルに法線が近いほど光る
    float3 halfVec = normalize(sunDir + viewDir);
    float  spec = pow(saturate(dot(normal, halfVec)), specularPower) * specularIntensity;

    // 視線が水平に近いほど空を映して地平線の色へ寄る。距離フォグも兼ねている
    float fresnel = saturate(pow(1.0 - saturate(abs(viewDir.y)), fresnelPower) * fresnelStrength);
    color = lerp(color, horizonColor, fresnel);

    // ギラつきはフォグに沈めたくないので最後に足す
    color += spec * (1.0 - fresnel * 0.7);

    return float4(color, 1.0);
}