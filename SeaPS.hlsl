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
    float3 skyZenithColor;    // 空の天頂色。映り込みのグラデーションに使う(SkyPSと同じ値)

    float  simStrength;       // 波動方程式の波紋を足す強さ
    float  simTileScale;      // 1 / 波紋グリッド1枚のワールド長
    float  simEnabled;        // 0で無効
    float  simPadding;
};

// 波動方程式(WaveSim)で計算した高さグリッド。
// CPU側で毎フレーム更新され、周期境界なのでWRAPサンプラーでタイルとして敷き詰められる。
Texture2D    waveHeightTex : register(t1);
SamplerState waveSampler   : register(s1);

// ワールド座標(x, z)の位置にある波紋の高さ
float simHeight(float2 worldXZ)
{
    float v = waveHeightTex.Sample(waveSampler, worldXZ * simTileScale).r * simStrength;
    return (simEnabled < 0.5) ? 0.0 : v;
}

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

    // 波動方程式の波紋を同じ3点で足す。
    // pはwaveScaleを掛けた座標なので、ワールド単位のずらし幅はeps/waveScaleになる。
    // 高さに足してから法線を取るので、波紋の傾きが陰影と反射にそのまま現れる。
    float2 wxz  = input.worldPos.xz;
    float  wEps = eps / max(waveScale, 0.0001);
    h  += simHeight(wxz);
    hx += simHeight(wxz + float2(wEps, 0.0));
    hz += simHeight(wxz + float2(0.0, wEps));

    // 遠景ほど波を薄くする。
    // オクターブを減らしても基本波長の縞は残り、遠くでは1ピクセルに何本も入って固まった筋になる。
    // 法線の起伏と色の明暗を距離で連続的に弱め、遠くは空を映す平らな面へ近づける。
    // 0.6を大きくすると近くから薄くなり、小さくすると遠くまで波が残る。
    float farFade = saturate(1.0 - dist * detailFade * 0.6);
    farFade *= farFade;

    // 傾き(h-hx, h-hz)を横成分、epsを上成分に置くと、その方向が法線になる。
    float3 normal = normalize(float3((h - hx) * waveHeight * farFade,
                                     eps,
                                     (h - hz) * waveHeight * farFade));

    // 色に使う高さも平らへ寄せる(0.45は谷と峰の中間あたり)。差分を取った後に行うこと
    h = lerp(0.45, h, farFade);

    float3 sunDir = normalize(sunDirection);
    float3 sunColor = float3(1.0, 0.96, 0.88);   // 太陽光はわずかに暖色

    // フレネルと映り込みには、真上へ寄せてなだらかにした法線を使う。
    // 細かい法線をそのまま使うと、波の面ごとに水の色と空の色がパッと切り替わり、
    // 画面中が細い筋だらけになる。ギラつきだけ細かい法線で拾えば十分。
    float3 smoothNormal = normalize(lerp(float3(0.0, 1.0, 0.0), normal, 0.3));

    // ---- 1. フレネル(Schlick) ----
    // 水は「真上から見るとほぼ透けて、斜めから見るとほぼ鏡」になる。
    // 以前は視線の高さだけで決めていたので波ごとの変化がなく、塗った色に光を当てただけに見えた。
    // 法線を使って面ごとに計算すると、峰の向こう側の斜面だけ空を映す、という水らしい模様になる。
    float NdotV = saturate(dot(smoothNormal, viewDir));
    float fresnel = 0.02 + 0.85 * pow(1.0 - NdotV, 5.0);

    // ---- 2. 空の映り込み ----
    // 反射ベクトルが上を向くほど天頂の色、水平に近いほど地平線の色。
    // SkyPS.hlslのグラデーションと同じ式(0.55はgradientPowerの既定値)。
    float3 reflDir = reflect(-viewDir, smoothNormal);
    float3 skyColor = lerp(horizonColor, skyZenithColor, pow(saturate(reflDir.y), 0.55));

    // 水面は空をそのまま100%では映さない。少し暗く青寄りにすると、
    // 地平線際でも海が空よりわずかに濃く残り、境界が1本の線として見える
    skyColor *= float3(0.72, 0.80, 0.92);

    // 太陽の方向を映す面には明るい帯(サンパス)ができる
    float sunPath = pow(saturate(dot(reflDir, sunDir)), 24.0);
    skyColor += sunColor * sunPath * 0.5;

    // ---- 3. 水の中の色 ----
    // 谷は深く暗い色、峰は薄くて光が透けるので明るい色。
    // 太陽を背にした峰ほど透けて見えるので、その分だけ浅色を足す(散乱の代用)。
    float3 waterColor = lerp(deepColor, shallowColor, saturate(h) * 0.7);
    float backlight = saturate(dot(viewDir, -sunDir) * 0.5 + 0.5) * saturate(h);
    waterColor += shallowColor * backlight * 0.35;

    // 水は拡散反射がほとんど無いので、太陽の当たり方はごく弱くしか乗せない
    waterColor *= 0.8 + 0.2 * saturate(dot(normal, sunDir));

    // 峰の白波。細かい波が見えている近距離だけに出す
    float foam = smoothstep(0.72, 0.95, h) * foamIntensity * saturate(detail - 1.5);
    waterColor = lerp(waterColor, float3(0.9, 0.93, 0.95), saturate(foam));

    // ---- 4. 合成 ----
    // 真上から見た面は水の色、斜めから見た面は空の色
    float3 color = lerp(waterColor, skyColor, saturate(fresnel));

    // 太陽のギラつき。芯(鋭い)と周りの柔らかい光の2段構え。
    // フレネルを掛けると、遠くの海ほど眩しく、足元は落ち着いた光り方になる
    float3 halfVec = normalize(sunDir + viewDir);
    float  NdotH = saturate(dot(normal, halfVec));
    float  spec = pow(NdotH, specularPower) * specularIntensity
                + pow(NdotH, specularPower * 0.12) * specularIntensity * 0.08;
    color += sunColor * spec * (0.25 + 0.75 * fresnel);

    // ---- 5. 地平線へ溶かす ----
    // 空と同じ式。距離フォグも兼ねる
    float haze = saturate(pow(1.0 - saturate(abs(viewDir.y)), fresnelPower) * fresnelStrength);
    color = lerp(color, horizonColor, haze);

    return float4(color, 1.0);
}
