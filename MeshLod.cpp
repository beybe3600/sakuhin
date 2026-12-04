#include "MeshLod.h"
#include <unordered_map>
#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace
{
    // マスの座標(各21ビット)を1つの64ビットの鍵にする
    uint64_t CellKey(int x, int y, int z)
    {
        return  ((uint64_t)(uint32_t)x & 0x1FFFFFull)
             | (((uint64_t)(uint32_t)y & 0x1FFFFFull) << 21)
             | (((uint64_t)(uint32_t)z & 0x1FFFFFull) << 42);
    }

    struct Cluster
    {
        XMFLOAT3 pos    = { 0.0f, 0.0f, 0.0f };   // 位置の合計(最後に個数で割る)
        XMFLOAT3 normal = { 0.0f, 0.0f, 0.0f };
        int count = 0;
    };

    // 出力する頂点の鍵。同じマスでもUVが違えば別の頂点にする
    struct VertKey
    {
        uint64_t cell;
        int32_t u, v;
        bool operator==(const VertKey& o) const { return cell == o.cell && u == o.u && v == o.v; }
    };
    struct VertKeyHash
    {
        size_t operator()(const VertKey& k) const
        {
            uint64_t h = k.cell * 0x9E3779B97F4A7C15ull;
            h ^= (uint64_t)(uint32_t)k.u + 0x7F4A7C15ull + (h << 6) + (h >> 2);
            h ^= (uint64_t)(uint32_t)k.v + 0x9E3779B9ull + (h << 6) + (h >> 2);
            return (size_t)h;
        }
    };

    // UVは1/4096単位で同じとみなす(浮動小数の誤差で別頂点に分かれないように)
    int32_t QuantizeUV(float t) { return (int32_t)std::lround(t * 4096.0f); }
}

void SimplifyMeshByClustering(const std::vector<Renderer::ModelVertex>& inVerts,
                              const std::vector<uint32_t>& inIndices,
                              int gridResolution,
                              std::vector<Renderer::ModelVertex>& outVerts,
                              std::vector<uint32_t>& outIndices)
{
    outVerts.clear();
    outIndices.clear();
    if (inVerts.empty() || inIndices.size() < 3 || gridResolution < 1) return;

    XMFLOAT3 bmin = inVerts[0].pos, bmax = inVerts[0].pos;
    for (const auto& v : inVerts)
    {
        bmin.x = (std::min)(bmin.x, v.pos.x); bmax.x = (std::max)(bmax.x, v.pos.x);
        bmin.y = (std::min)(bmin.y, v.pos.y); bmax.y = (std::max)(bmax.y, v.pos.y);
        bmin.z = (std::min)(bmin.z, v.pos.z); bmax.z = (std::max)(bmax.z, v.pos.z);
    }

    // マスの大きさは高さから決める。岩の群れは横に広く背が低いので、一番長い辺で決めると
    // 1つ1つの岩に対してマスが粗くなりすぎる
    float height = bmax.y - bmin.y;
    if (height <= 0.0f)
        height = (std::max)(bmax.x - bmin.x, bmax.z - bmin.z);
    if (height <= 0.0f) return;
    const float cellSize = height / (float)gridResolution;

    // 頂点ごとのマスと、マスごとの平均位置
    std::vector<uint64_t> vertCell(inVerts.size());
    std::unordered_map<uint64_t, Cluster> clusters;
    clusters.reserve(inVerts.size() / 4 + 1);
    for (size_t i = 0; i < inVerts.size(); i++)
    {
        const XMFLOAT3& p = inVerts[i].pos;
        const int cx = (int)std::floor((p.x - bmin.x) / cellSize);
        const int cy = (int)std::floor((p.y - bmin.y) / cellSize);
        const int cz = (int)std::floor((p.z - bmin.z) / cellSize);
        const uint64_t key = CellKey(cx, cy, cz);
        vertCell[i] = key;

        Cluster& c = clusters[key];
        c.pos.x += p.x; c.pos.y += p.y; c.pos.z += p.z;
        c.normal.x += inVerts[i].normal.x;
        c.normal.y += inVerts[i].normal.y;
        c.normal.z += inVerts[i].normal.z;
        c.count++;
    }

    std::unordered_map<VertKey, uint32_t, VertKeyHash> remap;
    remap.reserve(clusters.size() * 2);
    outIndices.reserve(inIndices.size() / 2);

    for (size_t t = 0; t + 2 < inIndices.size(); t += 3)
    {
        const uint32_t i0 = inIndices[t], i1 = inIndices[t + 1], i2 = inIndices[t + 2];
        if (i0 >= inVerts.size() || i1 >= inVerts.size() || i2 >= inVerts.size()) continue;

        // 2頂点が同じマスなら三角形はつぶれて線か点になるので捨てる
        const uint64_t c0 = vertCell[i0], c1 = vertCell[i1], c2 = vertCell[i2];
        if (c0 == c1 || c1 == c2 || c0 == c2) continue;

        const uint32_t src[3] = { i0, i1, i2 };
        for (uint32_t s : src)
        {
            const Renderer::ModelVertex& in = inVerts[s];
            const VertKey key{ vertCell[s], QuantizeUV(in.uv.x), QuantizeUV(in.uv.y) };
            auto it = remap.find(key);
            if (it == remap.end())
            {
                const Cluster& c = clusters[vertCell[s]];
                const float inv = 1.0f / (float)c.count;
                Renderer::ModelVertex out = in;
                out.pos = { c.pos.x * inv, c.pos.y * inv, c.pos.z * inv };
                const XMVECTOR n = XMLoadFloat3(&c.normal);
                if (XMVectorGetX(XMVector3LengthSq(n)) > 1e-12f)
                    XMStoreFloat3(&out.normal, XMVector3Normalize(n));

                const uint32_t newIndex = (uint32_t)outVerts.size();
                outVerts.push_back(out);
                it = remap.emplace(key, newIndex).first;
            }
            outIndices.push_back(it->second);
        }
    }

    // 減っていなければ作る意味がない
    if (outIndices.size() >= inIndices.size())
    {
        outVerts.clear();
        outIndices.clear();
    }
}
