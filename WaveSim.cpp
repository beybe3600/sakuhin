#include "WaveSim.h"
#include <cmath>
#include <algorithm>

void WaveSim::Init(int gridSize)
{
    N = gridSize;
    prev.assign(N * N, 0.0f);
    cur.assign(N * N, 0.0f);
    next.assign(N * N, 0.0f);
}

void WaveSim::Clear()
{
    std::fill(prev.begin(), prev.end(), 0.0f);
    std::fill(cur.begin(), cur.end(), 0.0f);
    std::fill(next.begin(), next.end(), 0.0f);
}

void WaveSim::Step()
{
    if (N == 0) return;

    for (int y = 0; y < N; y++)
    {
        // 周期境界。0の左隣はN-1、N-1の右隣は0
        const int yp = (y + 1) % N;
        const int ym = (y + N - 1) % N;
        const float* rowC = &cur[y * N];
        const float* rowP = &cur[yp * N];
        const float* rowM = &cur[ym * N];
        const float* rowPrev = &prev[y * N];
        float* rowNext = &next[y * N];

        for (int x = 0; x < N; x++)
        {
            const int xp = (x + 1) % N;
            const int xm = (x + N - 1) % N;

            const float h = rowC[x];

            // 隣4マスの平均との差(離散ラプラシアン)。周りより低ければ引き上げられ、高ければ引き下げられる
            const float laplacian = rowC[xp] + rowC[xm] + rowP[x] + rowM[x] - 4.0f * h;

            // ご提示の式そのもの。2h - h(t-1) が「今の速度で進み続ける」項、c*laplacian が復元力
            const float v = 2.0f * h + c * laplacian - rowPrev[x];

            rowNext[x] = v * damping;
        }
    }

    // t+1 が新しい t に、t が新しい t-1 になる。バッファを回すだけで中身はコピーしない
    std::swap(prev, cur);
    std::swap(cur, next);
}

void WaveSim::AddImpulse(float worldX, float worldZ, float radius, float strength)
{
    if (N == 0 || tileSize <= 0.0f) return;

    // ワールド座標 → グリッド座標。タイルの繰り返しなので小数部だけ取る
    auto toGrid = [&](float w) {
        float u = w / tileSize;
        u -= std::floor(u);
        return u * N;
    };
    const float gx = toGrid(worldX);
    const float gz = toGrid(worldZ);
    const float gr = radius / tileSize * N;   // 半径もグリッド単位へ
    const int   ir = (std::max)(1, (int)std::ceil(gr));

    // 中心が1、縁で0になる滑らかな山を足す。
    // 角張った形を足すと、その角がそのまま波紋になって残る
    for (int dy = -ir; dy <= ir; dy++)
    for (int dx = -ir; dx <= ir; dx++)
    {
        const float d2 = (float)(dx * dx + dy * dy);
        if (d2 > gr * gr) continue;

        const float falloff = 1.0f - d2 / (gr * gr);
        const int x = ((int)gx + dx + N) % N;
        const int y = ((int)gz + dy + N) % N;
        cur[y * N + x] += strength * falloff * falloff;
    }
}