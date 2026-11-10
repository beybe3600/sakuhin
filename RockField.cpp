#include "RockField.h"
#include "Collision.h"
#include <cmath>
#include <algorithm>

using namespace DirectX;

namespace
{
    // 2つの整数から乱数の種を作る。近いマス同士でも全く違う値になるよう、よく混ぜる
    unsigned int HashCell(int cx, int cz, unsigned int seed)
    {
        unsigned int h = seed;
        h ^= (unsigned int)cx * 0x8da6b343u;
        h ^= (unsigned int)cz * 0xd8163841u;
        h ^= h >> 16; h *= 0x7feb352du;
        h ^= h >> 15; h *= 0x846ca68bu;
        h ^= h >> 16;
        return h;
    }

    // 種を進めながら0～1の乱数を返す(xorshift)
    float NextRand01(unsigned int& state)
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return (state & 0xFFFFFFu) / (float)0x1000000;
    }
}

void RockField::SetModel(const XMFLOAT3& bmin, const XMFLOAT3& bmax, const std::vector<Box>& hitBoxes)
{
    boundsMin = bmin;
    boundsMax = bmax;
    boxes = hitBoxes;
    hasBounds = (bmax.y > waterlineY);

    // 回転しても収まるよう、原点から四隅までの水平距離の最大を半径にする
    const float ax = (std::max)(std::fabs(bmin.x), std::fabs(bmax.x));
    const float az = (std::max)(std::fabs(bmin.z), std::fabs(bmax.z));
    modelRadius = std::sqrt(ax * ax + az * az);
}

bool RockField::RockInCell(int cx, int cz, RockInstance& out) const
{
    unsigned int state = HashCell(cx, cz, seed);
    if (state == 0) state = 1;   // xorshiftは0から抜け出せない

    if (NextRand01(state) > density) return false;

    // マスの中でずらす。端に寄りすぎると隣のマスの岩とくっつくので、内側15%～85%に収める
    const float x = (cx + 0.15f + 0.7f * NextRand01(state)) * cellSize;
    const float z = (cz + 0.15f + 0.7f * NextRand01(state)) * cellSize;
    if (x * x + z * z < clearRadius * clearRadius) return false;

    // 高さは「水面から一番高い所まで」で決める
    const float height = heightMin + (heightMax - heightMin) * NextRand01(state);
    const float modelHeight = boundsMax.y - waterlineY;

    out.scale = height / modelHeight;
    out.yaw = NextRand01(state) * XM_2PI;
    // モデルの水面(waterlineY)が海面よりsinkDepthだけ下に来るように原点の高さを決める。
    // 底(boundsMin.y)に合わせると、群れの中で底の高さが違う岩(低い岩礁など)が浮いてしまう
    out.pos = { x, seaLevel - sinkDepth - waterlineY * out.scale, z };
    return true;
}

void RockField::Gather(const XMFLOAT3& center, float radius, std::vector<RockInstance>& out) const
{
    out.clear();
    if (!enabled || !hasBounds || cellSize <= 0.0f) return;

    // 隣のマスの岩が端だけはみ出してくることがあるので、群れの最大半径ぶん広くマスを見る
    const float margin = modelRadius * heightMax / (std::max)(boundsMax.y - waterlineY, 0.0001f);
    const int x0 = (int)std::floor((center.x - radius - margin) / cellSize);
    const int x1 = (int)std::floor((center.x + radius + margin) / cellSize);
    const int z0 = (int)std::floor((center.z - radius - margin) / cellSize);
    const int z1 = (int)std::floor((center.z + radius + margin) / cellSize);

    for (int cz = z0; cz <= z1; cz++)
    for (int cx = x0; cx <= x1; cx++)
    {
        RockInstance r;
        if (!RockInCell(cx, cz, r)) continue;

        // 岩の中心が範囲の外でも、岩(群れ)の端が入っていれば集める
        const float dx = r.pos.x - center.x;
        const float dz = r.pos.z - center.z;
        const float reach = radius + HorizontalRadius(r);
        if (dx * dx + dz * dz > reach * reach) continue;
        out.push_back(r);
    }
}

XMMATRIX RockField::WorldMatrix(const RockInstance& r) const
{
    return XMMatrixScaling(r.scale, r.scale, r.scale) *
           XMMatrixRotationY(r.yaw) *
           XMMatrixTranslation(r.pos.x, r.pos.y, r.pos.z);
}

bool RockField::IntersectSegment(const XMFLOAT3& p0, const XMFLOAT3& p1, float radius, float& outT) const
{
    if (!enabled || !hasBounds) return false;

    // 線分の中点の周りの岩だけを調べる(Gatherが岩の半径ぶんの余裕を足してくれる)
    const XMFLOAT3 mid = { (p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f, (p0.z + p1.z) * 0.5f };
    const float dx = p1.x - p0.x, dy = p1.y - p0.y, dz = p1.z - p0.z;
    const float halfLen = 0.5f * std::sqrt(dx * dx + dy * dy + dz * dz);

    std::vector<RockInstance> nearRocks;
    Gather(mid, halfLen, nearRocks);

    bool hit = false;
    float nearestT = 2.0f;
    for (const RockInstance& r : nearRocks)
    {
        const XMMATRIX world = WorldMatrix(r);
        const XMVECTOR rot = XMQuaternionRotationRollPitchYaw(0.0f, r.yaw, 0.0f);

        // 岩1つずつの箱で調べる。横だけ縮める(岩は上へ細くなるので箱より痩せている)
        for (const Box& b : boxes)
        {
            const XMFLOAT3 localCenter = { (b.min.x + b.max.x) * 0.5f,
                                           (b.min.y + b.max.y) * 0.5f,
                                           (b.min.z + b.max.z) * 0.5f };
            XMFLOAT3 center;
            XMStoreFloat3(&center, XMVector3TransformCoord(XMLoadFloat3(&localCenter), world));
            const XMFLOAT3 half = { (b.max.x - b.min.x) * 0.5f * hitShrink * r.scale,
                                    (b.max.y - b.min.y) * 0.5f * r.scale,
                                    (b.max.z - b.min.z) * 0.5f * hitShrink * r.scale };

            float t = 0.0f;
            if (SegmentVsOBB(p0, p1, center, rot, half, radius, t) && t < nearestT)
            {
                nearestT = t;
                hit = true;
            }
        }
    }

    if (hit) outT = nearestT;
    return hit;
}
