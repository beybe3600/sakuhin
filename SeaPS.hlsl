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
    float  crossAngle;        // 波を風向きの左右に散らす範囲(片側の最大角)
    float  sharpness;         // 峰の尖り。大きいほど鋭い

    float  warpAmount;        // 直線の波をノイズで歪める量
    float3 skyZenithColor;    // 空の天頂色。映り込みのグラデーションに使う(SkyPSと同じ値)

    float  simStrength;       // 波動方程式の波紋を足す強さ
    float  simTileScale;      // 1 / 波紋グリッド1枚のワールド長
    float  simEnabled;        // 0で無効
    float  octaveFalloff;     // 波を1本重ねるごとに強さを掛ける倍率。小さいほど細かい波が弱い
};

// 海面に漂う霧。岩(RockPS)と同じものをb2で受け取る
#include "SceneFog.hlsli"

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

// グリッド1マスのワールド長。
// 傾きを1マスより細かい間隔で取ると、バイリニア補間の傾きがマスの中で一定になり、
// マスの境目で法線が切り替わって四角いブロックが見える。差分の間隔はこれより狭くしない
float simCellSize()
{
    float w, hgt;
    waveHeightTex.GetDimensions(w, hgt);
    return 1.0 / max(simTileScale * w, 0.0001);
}

// 波紋を効かせる範囲(1で全部、0で無し)。
// グリッドはタイルとして海全体に敷き詰めているので、1か所の波紋がタイル幅おきに全部の場所へ写る。
// カメラを中心にタイルの半分までに絞れば、その円はタイル1枚に収まり、写しが2つ入ることはない
float simRangeMask(float2 worldXZ)
{
    float halfTile = 0.5 / max(simTileScale, 0.000001);
    float d = length(worldXZ - cameraPos.xz);
    return 1.0 - smoothstep(halfTile * 0.6, halfTile, d);
}

struct PS_IN
{
    float4 pos      : SV_POSITION;
    float2 uv       : TEXCOORD0;
    float3 worldPos : TEXCOORD1;
};

// ---- 値ノイズ ----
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

// ---- 泡の模様(ホワイトウォーター用) ----
// 以前はセルノイズの境目を白くしていたが、境目が直線なので割れた氷やポリゴンの網目に見えた。
// 実際の白波は、もこもこした塊が流れの向きに引き伸ばされた筋になっている。
// そこで、流れ(風下)の向きに伸ばした座標で、歪ませたfBm(値ノイズの重ね合わせ)を使う。
// 戻り値は0～1。大きいほど泡が厚い
float foamPattern(float2 p, float2 wind, float t)
{
    // 風下をx、その横をyとする座標へ直し、風下方向に少しだけ引き伸ばす。
    // 斜めの座標にすると値ノイズの格子の向きも目立たなくなる。
    // 以前は0.4(2.5倍の引き伸ばし)で、泡が櫛の歯のような縦筋に割れて見えていた
    float2 side = float2(-wind.y, wind.x);
    float2 q = float2(dot(p, wind) * 0.75, dot(p, side));
    q.x -= t * 0.12;   // 泡はゆっくり風下へ流れる

    // 座標を一度歪ませて、塊の輪郭をもこもこさせる
    q += (float2(seaNoise(q * 1.3), seaNoise(q * 1.3 + 5.2)) - 0.5) * 0.9;

    // 大きな塊から細かい泡立ちまで4段重ねる
    float n = 0.0;
    float a = 0.5;
    float f = 3.0;
    float norm = 0.0;
    [unroll]
    for (int i = 0; i < 4; i++)
    {
        n    += seaNoise(q * f + i * 3.1) * a;
        norm += a;
        f *= 2.1;
        a *= 0.5;
    }
    // 値ノイズの重ね合わせは0.5付近に集まるので、0～1に広げる
    return saturate((n / norm - 0.25) * 2.0);
}

// 1にすると泡の量だけを白黒で出す(確認用)
#define SEA_DEBUG_FOAM 0

// 重ねる波の本数。3点サンプリングなので実際はこの3倍計算される
#define SEA_WAVES 12

// 白く砕ける波の本数。長い波(iが小さい)だけが砕ける
#define SEA_WHITECAP_WAVES 6

static const float SEA_PI  = 3.14159265;
static const float SEA_TAU = 6.28318531;

float2 seaDir(float a) { return float2(cos(a), sin(a)); }

// 向きと細かさの違う波を多数重ねた高さ(0～1)。
// detailは「どこまで細かい波を使うか」で、遠景ほど少なくする。
//
// 以前は1-|sin|の波列を4本重ねていたが、峰で傾きが途切れて細い光る線になり、
// 同じ形の三日月が並んで鱗のように見えていた。
//
// whitecapには白く砕けた泡の量(0～1)を返す。
// 差分を取らず、波1本ずつの位相から求めるので、波紋のグリッドや差分の間隔とは関係しない。
// 法線用の2回の呼び出しでは使わないので、そちらの計算はコンパイラが省く。
float seaHeight(float2 p, float t, float detail, out float whitecap)
{
    // 歪みは波ごとではなく座標に1回だけかける。全体が同じ流れに乗り、計算も軽い。
    // noise(p - wind*s) なので歪みの模様も風下へ流れる
    float2 wind = seaDir(windAngle);
    float2 q = p * 0.35 - wind * t * 0.05;
    p += (float2(seaNoise(q), seaNoise(q + 17.3)) - 0.5) * warpAmount * 0.3;

    // 砕ける波の群れ。実際の海でも白波はどの峰にも立つのではなく、波が重なって高くなる群れに集まる。
    // 群れは波の半分くらいの速さで風下へ進む(深水波の群速度)。
    // 荒れた海(waveHeightが大きい)ほど、しきい値が下がって砕ける範囲が広がる
    float groupNoise = seaNoise(p * 0.25 - wind * t * 0.35);
    float groupStart = lerp(0.75, 0.35, saturate(waveHeight / 4.0));
    float breaking = smoothstep(groupStart, groupStart + 0.3, groupNoise);
    float foamMax = 0.0;

    // 白波の切れ端。峰の線は波の向きに長く続くので、そのまま白くすると「線の上に白を塗った」ように見える。
    // 実際の白波は峰のところどころで短く砕けるので、十数ワールドほどの斑で区切る。
    // 押し流す前の座標で取り、泡と同じくゆっくり風下へ流す
    float segment = smoothstep(0.3, 0.65, seaNoise(p * 1.4 + float2(31.7, -12.9) - wind * t * 0.3));

    float amp = 1.0;
    float freq = 2.0;            // exp(sin)は1-|sin|の倍の周期なので、2倍から始めて波長をそろえる
    float sum = 0.0;
    float norm = 0.0;

    // detail 1～4 → 3～12本。最後の1本だけ滑らかに消して、境界が輪にならないようにする
    float active = detail * (SEA_WAVES / 4.0);

    [unroll]
    for (int i = 0; i < SEA_WAVES; i++)
    {
        float w = saturate(active - (float)i);

        // 向きは風向き±crossAngleの範囲に黄金比で散らす。
        // 等間隔に並べると交差の縞になり、同じ強さの2本だと菱形になる
        float spread = (frac(i * 0.618034) * 2.0 - 1.0) * crossAngle;
        float2 dir = seaDir(windAngle + spread);

        // tを引くほどdirの向きへ進む。sqrt(freq)は深水波の分散関係(長い波ほど速い)の近似
        float phase = dot(p, dir) * freq - t * sqrt(freq) + i * 1.7;

        // exp(sin-1)は峰が尖って谷が広いが、峰でも傾きが途切れないので光る線が出ない
        float wave = exp((sin(phase) - 1.0) * sharpness);

        // 峰で砕けた泡は、峰が通り過ぎた後ろに尾を引いて薄れていく。
        // 峰はsin(phase)=1、つまりphase=π/2の所。波は進むほどphaseが減るので、
        // (π/2 - phase)を0～2πに折り返した値が「峰が過ぎてからどれだけ経ったか」になる。
        // 峰の手前(rampの幅)でゆっくり立ち上げてから減衰させる。
        // 以前はrampが0.35と短く、峰の線のところで泡がくっきり始まって、まっすぐな白い縁ができていた
        if (i < SEA_WHITECAP_WAVES)
        {
            const float ramp = 0.9;
            float since = SEA_PI * 0.5 + ramp - phase;
            since -= SEA_TAU * floor(since / SEA_TAU);
            float trail = smoothstep(0.0, ramp, since) * exp(-max(since - ramp, 0.0) * 0.9);
            foamMax = max(foamMax, trail * amp * w);
        }

        // 細かい波を大きい波の傾きに沿って押し流す。細かい波が峰に集まり、平らな所は静かになる
        p -= dir * wave * cos(phase) * amp * 0.28 / freq;

        sum  += wave * amp * w;
        norm += amp * w;

        // 傾きは「強さ×細かさ」で決まる。細かさは1本ごとに1.18倍なので、
        // 強さを0.82倍にしていた頃は傾きがほぼ同じ(×0.97)まま足され、細かい波の峰まで大きなうねりと
        // 同じくらいくっきりした線になって浮き彫りに見えていた。
        // 0.70なら1本ごとに傾きが約0.83倍になり、一番細かい波の傾きは一番大きい波の1/10ほどになる
        freq *= 1.18;
        amp  *= octaveFalloff;
    }

    float h = sum / max(norm, 0.0001);

    // 実際に海面が高い所(うねりの峰の上)ほど泡を立てる。低い所でも尾の名残は少し残す。
    // 切れ端と峰の条件で減った分は1.5倍して、全体の泡の量を以前に近づける
    float crest = smoothstep(0.35, 0.75, h);
    whitecap = saturate(foamMax * breaking * segment * (0.5 + 0.5 * crest) * 1.5);
    return h;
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

    float whitecap, unused;
    float h  = seaHeight(p, t, detail, whitecap);
    float hx = seaHeight(p + float2(eps, 0.0), t, detail, unused);
    float hz = seaHeight(p + float2(0.0, eps), t, detail, unused);

    // 遠景ほど波を薄くする。
    // オクターブを減らしても基本波長の縞は残り、遠くでは1ピクセルに何本も入って固まった筋になる。
    // 法線の起伏と色の明暗を距離で連続的に弱め、遠くは空を映す平らな面へ近づける。
    // 0.6を大きくすると近くから薄くなり、小さくすると遠くまで波が残る。
    float farFade = saturate(1.0 - dist * detailFade * 0.6);
    farFade *= farFade;

    // うねりの傾き(pの1単位あたり)
    float2 slope = float2(hx - h, hz - h) / eps * waveHeight * farFade;

    // 波動方程式の波紋の傾き。うねりとは別に、波紋のグリッドに合わせた間隔で取る。
    // 間隔は1マス以上にし、遠景ではうねりと同じく距離に比例して広げる(ミップが無いのでその代わり)。
    // 中心差分にすると、1マス間隔でも傾きがマスの中で滑らかにつながる。
    float2 wxz     = input.worldPos.xz;
    float  wEps    = eps / max(waveScale, 0.0001);
    float  sEps    = max(simCellSize(), wEps);
    float  simMask = simRangeMask(wxz);
    float  simC    = simHeight(wxz);
    float2 simSlope = float2(simHeight(wxz + float2(sEps, 0.0)) - simHeight(wxz - float2(sEps, 0.0)),
                             simHeight(wxz + float2(0.0, sEps)) - simHeight(wxz - float2(0.0, sEps)))
                      / (2.0 * sEps);

    // 波紋の傾きはワールド単位なので、うねりと同じpの単位(1/waveScale倍)に直して足す。
    // うねりのfarFadeの代わりに範囲の制限を掛ける
    slope += simSlope / max(waveScale, 0.0001) * waveHeight * simMask;

    // 傾きを横成分、1を上成分に置くと、その方向が法線になる。
    float3 normal = normalize(float3(-slope.x, 1.0, -slope.y));

    // 色に使う高さも平らへ寄せる(0.45は谷と峰の中間あたり)
    h = lerp(0.45, h, farFade);

    // 波紋は盛り上がった所だけを、上限つきで足す。着水の輪の頂点が峰と同じ明るい色になる。
    // そのまま足すと±数の値が0～1前提の峰の色の判定を飽和させる。泡は下のホワイトウォーターで別に足す
    h += smoothstep(0.0, 1.0, simC) * simMask * 0.5;

    float3 sunDir = normalize(sunDirection);
    float3 sunColor = float3(1.0, 0.96, 0.88);   // 太陽光はわずかに暖色

    // フレネルと映り込みには、真上へ寄せてなだらかにした法線を使う。
    // 細かい法線をそのまま使うと、波の面ごとに水の色と空の色がパッと切り替わり、
    // 画面中が細い筋だらけになる。
    // ただし近くまで寄せすぎると映り込みが揺れずスライムのような光沢になるので、
    // 近くは細かい法線で空を映して揺らし、遠くだけ真上へ寄せる。
    float3 smoothNormal = normalize(lerp(float3(0.0, 1.0, 0.0), normal, lerp(0.3, 0.8, farFade)));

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
    // 透けて明るくなるのは薄い峰の先だけ。斜面全体を明るくするとゼリーのように見える。
    // 水は拡散反射がほとんど無いので、太陽の当たり方による陰影(N・L)は乗せない
    float  crest = pow(saturate(h), 3.0);
    float3 waterColor = lerp(deepColor, shallowColor, crest * 0.6);
    float backlight = saturate(dot(viewDir, -sunDir) * 0.5 + 0.5) * crest;
    waterColor += shallowColor * backlight * 0.35;

    // ---- ホワイトウォーター ----
    // 以前は高さがしきい値を超えた所だけを白くしていたので、峰の稜線に沿った細い線になり、
    // 峰が通り過ぎるとすぐ消えていた。今は「砕けた所に泡が立ち、峰の後ろに尾を引いて薄れる」量を使う。
    //
    // 泡の量(0～1)は、うねりの砕けた泡と、波紋の盛り上がり(着水の輪)の多い方。
    // 波紋は高さをそのまま使い(微分しない)、0～1に収めてから合わせる
    float simFoam  = smoothstep(0.2, 1.0, simC) * simMask;
    float coverage = max(whitecap, simFoam);

    // 細かい波が見えている近距離だけに出す。模様の細かい段は遠くでは1ピクセルより細くなりチラつく
    coverage = saturate(coverage * foamIntensity * 1.25 * saturate(detail - 1.5));

    // 泡の模様(0～1)。風下へ引き伸ばしたもこもこの塊
    float2 wind = float2(cos(windAngle), sin(windAngle));
    float pattern = foamPattern(p, wind, t);

    // 泡が少ない所は模様の濃い所だけが筋や斑として残り、多い所は塊がつながって白く埋まる。
    // 輪郭は広めにぼかし、泡の縁が水に透けて溶けるようにする。
    // ぼかし幅は画面上の変化量(fwidth)以上にして、少し離れても輪郭がギザギザにならないようにする
    // 輪郭のぼかしは0.45(以前は0.3)。芯も真っ白にはせず、0.9に抑えてわずかに水を透かす
    float threshold = 1.0 - coverage;
    float soft = max(0.45, fwidth(pattern) * 2.0);
    float foam = smoothstep(threshold - soft * 0.4, threshold + soft * 0.6, pattern) * saturate(coverage * 3.0) * 0.9;

    // 泡の厚み。しきい値をどれだけ超えたかで、厚い所は白く、薄い縁は水の色が透けた灰青になる。
    // 一色の白で塗ると切り絵のように平たく見えるので、明暗の差で塊の立体感を出す
    float foamThick = saturate((pattern - threshold) / 0.35);

    // 泡の下には巻き込まれた気泡があり、水が白っぽい青緑に明るく見える。
    // 泡の縁が透けた所もこの色になるので、泡の塊が水に浮いているように見える
    waterColor = lerp(waterColor, shallowColor * 1.5 + 0.05, coverage * 0.35);

    // ---- 4. 合成 ----
    // 真上から見た面は水の色、斜めから見た面は空の色
    float3 color = lerp(waterColor, skyColor, saturate(fresnel));

    // 太陽のギラつき。鋭い芯だけにする。
    // 以前あった広く柔らかい2段目の光は、うねり全体に乗ってジェルの光沢に見えていた。
    // フレネルを掛けると、遠くの海ほど眩しく、足元は落ち着いた光り方になる
    float3 halfVec = normalize(sunDir + viewDir);
    float  NdotH = saturate(dot(normal, halfVec));
    float  spec = pow(NdotH, specularPower) * specularIntensity;
    color += sunColor * spec * (0.25 + 0.75 * fresnel);

    // 白波は泡なので鏡面反射せず、空の映り込みの上に乗る。
    // フレネルより前で混ぜると、斜めから見たとき空の色に消されてしまう。
    float3 foamBase  = lerp(float3(0.62, 0.72, 0.78), float3(0.95, 0.97, 0.98), foamThick);
    // 泡の陰影には、真上へ寄せたなだらかな法線を使う。
    // 細かい法線だと、泡の上にも波の峰の線が浮き出てしまう
    float3 foamColor = foamBase * (0.75 + 0.25 * saturate(dot(smoothNormal, sunDir)));
    color = lerp(color, foamColor, foam);

#if SEA_DEBUG_FOAM
    // 白が描かれた泡、灰色が泡の量(模様で千切る前)
    return float4(lerp(coverage.xxx * 0.35, 1.0.xxx, foam), 1.0);
#endif

    // ---- 5. 地平線へ溶かす ----
    // 空と同じ式。距離フォグも兼ねる
    float haze = saturate(pow(1.0 - saturate(abs(viewDir.y)), fresnelPower) * fresnelStrength);
    color = lerp(color, horizonColor, haze);

    // ---- 6. 海面に漂う霧 ----
    // 岩と同じ霧(SceneFog.hlsli)。上の地平線への溶かし込みは見下ろす角度で決まるが、
    // こちらは距離で決まるので、遠くの岩とその後ろの海が同じだけ霧に沈む
    color = ApplySceneFog(color, input.worldPos);

    return float4(color, 1.0);
}
