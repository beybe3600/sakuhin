#pragma once
#include <vector>

// 2次元の波動方程式を差分で解く高さ場。
//
//   h(t+1) = 2h + c( h(x+1) + h(x-1) + h(y+1) + h(y-1) - 4h ) - h(t-1)
//
// 海面のうねり(SeaPS.hlslのプロシージャル)はこのクラスとは無関係に動いている。
// こちらは「航跡や破片の着水など、何かが起きた場所から広がる波紋」を担当し、
// 結果をテクスチャにしてシェーダー側で足し合わせる。
// 弾やミサイルの着弾は海面を変形させず、GameSceneの水しぶき(粒子)で表現している。
//
// 式は波を「伝える」だけで「起こす」ことはしない。
// AddImpulseで誰かが値を書き込まない限り、グリッドはゼロのまま何も起きない。
class WaveSim
{
public:
    void Init(int gridSize);

    // 1ステップ進める。dtは受け取らない。
    // 差分法はステップ幅が変わると安定条件が崩れるので、呼び出し側で固定間隔で呼ぶこと。
    void Step();

    // ワールド座標(x, z)を中心に半径radius(ワールド単位)の盛り上がりを書き込む。
    // strengthが負なら凹み。弾着は凹み、その反動で周囲に輪が広がる。
    void AddImpulse(float worldX, float worldZ, float radius, float strength);

    void Clear();

    const std::vector<float>& Current() const { return cur; }
    int   GridSize() const { return N; }

    // ---- 調整用 ----
    // グリッドは端と端が繋がっている(周期境界)。
    // そのおかげでワールドUVでタイルとして無限に敷き詰められ、板を作り直さずに済む。
    // 反面、波紋はタイルの端まで行くと反対側から出てくる。
    float tileSize = 600.0f;   // グリッド1枚がワールドで何ユニットか

    // c は (伝播速度 * dt / マス幅)^2 に相当する。
    // 2次元のこの差分法は c > 0.5 で指数的に発散する(CFL条件)。速くしたければ回数を増やす。
    float c = 0.25f;

    // 毎ステップ掛ける減衰。1.0にすると計算誤差でエネルギーが溜まり続け、いずれ発散する。
    float damping = 0.992f;

private:
    int N = 0;
    std::vector<float> prev;   // h(t-1)
    std::vector<float> cur;    // h(t)
    std::vector<float> next;   // h(t+1) の書き込み先
};