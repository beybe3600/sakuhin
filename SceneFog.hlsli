// 海面に漂う霧(高さフォグ)。海(SeaPS)と岩(RockPS)で同じものを使う。
//
// 霧は海面で一番濃く、上へ行くほど指数的に薄くなる(厚みはfogFalloffの逆数くらい)。
// カメラから見たピクセルまでの視線に沿って霧の濃さを積分し、その量だけ霧の色に溶かす。
//
// 岩だけに霧を掛けると、岩の後ろの海が晴れたままなので「白っぽい岩」に見えるだけになる。
// 海と岩に同じ霧を掛けると、遠くの岩は後ろの海と一緒に霧に沈み、景色の中に溶ける。
// 岩の上の方は霧が薄いので、遠くでは根元が霞んで頂上だけがうっすら見える。

cbuffer SceneFogBuffer : register(b2)
{
    float3 fogColor;
    float  fogDensity;      // 海面での霧の濃さ(1ワールドあたり)
    float3 fogCameraPos;
    float  fogFalloff;      // 上へ行くほど薄くなる速さ。大きいほど霧の層が薄い
    float  fogSeaLevel;
    float  fogFadeStart;    // 岩をこの距離から消し始め、
    float  fogFadeEnd;      // この距離で完全に消す(描く距離の端で「ポッと出る」のを隠す)
    float  fogEnabled;      // 0で霧なし
};

// worldPosまでの視線が通る霧の量を0～1で返す
float SceneFogAmount(float3 worldPos)
{
    float3 d    = worldPos - fogCameraPos;
    float  dist = length(d);
    float  dirY = d.y / max(dist, 0.0001);

    // 霧の密度 a*exp(-b*高さ) を、カメラの高さh0から視線に沿って距離distまで積分する。
    //   ∫ a*exp(-b*(h0 + dirY*s)) ds = a*exp(-b*h0) * (1 - exp(-b*dirY*dist)) / (b*dirY)
    // 視線がほぼ水平(dirYが0に近い)ときは割り算が不安定なので、高さが変わらない場合の値(a*exp(-b*h0)*dist)を使う
    float h0 = fogCameraPos.y - fogSeaLevel;
    float b  = max(fogFalloff, 0.00001);
    float k  = b * dirY * dist;
    float path = (abs(k) < 0.0001) ? dist : (1.0 - exp(-k)) / (b * dirY);
    float amount = fogDensity * exp(-b * h0) * path;

    return (1.0 - exp(-amount)) * fogEnabled;
}

float3 ApplySceneFog(float3 color, float3 worldPos)
{
    return lerp(color, fogColor, SceneFogAmount(worldPos));
}
