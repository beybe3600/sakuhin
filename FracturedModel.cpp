#include "FracturedModel.h"
#include "ModelLoader.h"
#include <random>
#include <algorithm>

using namespace DirectX;

FracturedModel::~FracturedModel()
{
    if (vertexBuffer) vertexBuffer->Release();
    if (indexBuffer)  indexBuffer->Release();
}

bool FracturedModel::Build(Renderer& renderer, const std::string& objPath, int fragmentCount)
{
    std::vector<Renderer::ModelVertex> verts;
    std::vector<uint32_t> idx;
    if (!LoadObjModel(objPath, verts, idx)) return false;

    // LoadObjModelは頂点を展開して詰めるので、インデックスの連続3つが1三角形
    const int triCount = (int)(idx.size() / 3);
    if (triCount == 0) return false;
    if (fragmentCount < 1) fragmentCount = 1;
    if (fragmentCount > triCount) fragmentCount = triCount;

    // ---- 1. 各三角形の重心 ----
    std::vector<XMFLOAT3> triCenter(triCount);
    for (int t = 0; t < triCount; t++)
    {
        const XMFLOAT3& a = verts[idx[3 * t + 0]].pos;
        const XMFLOAT3& b = verts[idx[3 * t + 1]].pos;
        const XMFLOAT3& c = verts[idx[3 * t + 2]].pos;
        triCenter[t] = { (a.x + b.x + c.x) / 3.0f,
                         (a.y + b.y + c.y) / 3.0f,
                         (a.z + b.z + c.z) / 3.0f };
    }

    // ---- 2. シードをランダムに選ぶ ----
    // 起動のたびに割れ方が変わるとデバッグしづらいので、シードは固定する
    std::mt19937 rng(12345);
    std::vector<XMFLOAT3> center(fragmentCount);
    {
        std::vector<int> order(triCount);
        for (int t = 0; t < triCount; t++) order[t] = t;
        std::shuffle(order.begin(), order.end(), rng);
        for (int k = 0; k < fragmentCount; k++) center[k] = triCenter[order[k]];
    }

    auto distSq = [](const XMFLOAT3& p, const XMFLOAT3& q)
    {
        float dx = p.x - q.x, dy = p.y - q.y, dz = p.z - q.z;
        return dx * dx + dy * dy + dz * dz;
    };

    // ---- 3-4. 最寄りシードへ割り当て → シードを平均へ置き直す(k-means) ----
    std::vector<int> label(triCount, 0);
    std::vector<bool> aliveCluster(fragmentCount, true);
    const int iterations = 3;
    for (int it = 0; it < iterations; it++)
    {
        for (int t = 0; t < triCount; t++)
        {
            int best = -1;
            float bestD = 0.0f;
            for (int k = 0; k < fragmentCount; k++)
            {
                if (!aliveCluster[k]) continue;
                float d = distSq(triCenter[t], center[k]);
                if (best < 0 || d < bestD) { best = k; bestD = d; }
            }
            label[t] = best;
        }

        std::vector<XMFLOAT3> sum(fragmentCount, XMFLOAT3{ 0.0f, 0.0f, 0.0f });
        std::vector<int> count(fragmentCount, 0);
        for (int t = 0; t < triCount; t++)
        {
            int k = label[t];
            sum[k].x += triCenter[t].x;
            sum[k].y += triCenter[t].y;
            sum[k].z += triCenter[t].z;
            count[k]++;
        }
        for (int k = 0; k < fragmentCount; k++)
        {
            if (count[k] == 0) { aliveCluster[k] = false; continue; }
            center[k] = { sum[k].x / count[k], sum[k].y / count[k], sum[k].z / count[k] };
        }
    }

    // ---- 5. 小さすぎるクラスタは最寄りの生きているクラスタへ併合 ----
    // 三角形数枚の破片は見た目がゴミになるだけなので潰す
    {
        const int minTris = 12;
        std::vector<int> count(fragmentCount, 0);
        for (int t = 0; t < triCount; t++) count[label[t]]++;
        for (int k = 0; k < fragmentCount; k++)
            if (count[k] < minTris) aliveCluster[k] = false;

        // 全部消えると困るので、最大のものは必ず残す
        int largest = 0;
        for (int k = 1; k < fragmentCount; k++)
            if (count[k] > count[largest]) largest = k;
        aliveCluster[largest] = true;

        for (int t = 0; t < triCount; t++)
        {
            if (aliveCluster[label[t]]) continue;
            int best = -1;
            float bestD = 0.0f;
            for (int k = 0; k < fragmentCount; k++)
            {
                if (!aliveCluster[k]) continue;
                float d = distSq(triCenter[t], center[k]);
                if (best < 0 || d < bestD) { best = k; bestD = d; }
            }
            label[t] = best;
        }
    }

    // ---- 6. クラスタ順に三角形を並べ替え、破片ごとに頂点を重心原点へ置き直す ----
    std::vector<Renderer::ModelVertex> newVerts;
    std::vector<uint32_t> newIdx;
    newVerts.reserve(verts.size());
    newIdx.reserve(idx.size());
    fragments.clear();

    for (int k = 0; k < fragmentCount; k++)
    {
        if (!aliveCluster[k]) continue;

        // この破片に属する三角形の頂点の平均をピボットにする
        XMFLOAT3 c = { 0.0f, 0.0f, 0.0f };
        int n = 0;
        for (int t = 0; t < triCount; t++)
        {
            if (label[t] != k) continue;
            for (int i = 0; i < 3; i++)
            {
                const XMFLOAT3& p = verts[idx[3 * t + i]].pos;
                c.x += p.x; c.y += p.y; c.z += p.z;
                n++;
            }
        }
        if (n == 0) continue;
        c = { c.x / n, c.y / n, c.z / n };

        Fragment f;
        f.startIndex = (UINT)newIdx.size();
        f.centroid = c;

        for (int t = 0; t < triCount; t++)
        {
            if (label[t] != k) continue;
            for (int i = 0; i < 3; i++)
            {
                Renderer::ModelVertex v = verts[idx[3 * t + i]];
                v.pos.x -= c.x;
                v.pos.y -= c.y;
                v.pos.z -= c.z;
                newIdx.push_back((uint32_t)newVerts.size());
                newVerts.push_back(v);
            }
        }
        f.indexCount = (UINT)newIdx.size() - f.startIndex;
        fragments.push_back(f);
    }

    // ---- 7. VB/IBを作る(Model::LoadFromFileと同じ) ----
    if (vertexBuffer) { vertexBuffer->Release(); vertexBuffer = nullptr; }
    if (indexBuffer)  { indexBuffer->Release();  indexBuffer = nullptr; }

    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_DEFAULT;
    vbd.ByteWidth = (UINT)(sizeof(Renderer::ModelVertex) * newVerts.size());
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit{ newVerts.data() };
    if (FAILED(renderer.device->CreateBuffer(&vbd, &vinit, &vertexBuffer))) return false;

    D3D11_BUFFER_DESC ibd{};
    ibd.Usage = D3D11_USAGE_DEFAULT;
    ibd.ByteWidth = (UINT)(sizeof(uint32_t) * newIdx.size());
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit{ newIdx.data() };
    if (FAILED(renderer.device->CreateBuffer(&ibd, &iinit, &indexBuffer))) return false;

    active = false;
    elapsed = 0.0f;
    return true;
}

void FracturedModel::Explode(const XMFLOAT3& planePos, XMVECTOR planeRot,
                             const XMFLOAT3& planeVel, float modelScale)
{
    // 見た目のばらつきは毎回変わってよいので、こちらは固定しない
    std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);

    XMVECTOR planePosV = XMLoadFloat3(&planePos);

    for (auto& f : fragments)
    {
        // 破片の重心を機体ローカル→ワールドへ
        XMVECTOR offset = XMVectorScale(XMLoadFloat3(&f.centroid), modelScale);
        XMVECTOR worldOffset = XMVector3Rotate(offset, planeRot);
        XMStoreFloat3(&f.pos, planePosV + worldOffset);

        // 機体中心から外向きに飛ばす。中心付近の破片は方向が定まらないのでランダムで補う
        XMVECTOR dir = worldOffset;
        if (XMVectorGetX(XMVector3LengthSq(dir)) < 1e-6f)
            dir = XMVectorSet(unit(rng), unit(rng), unit(rng), 0.0f);
        dir = XMVector3Normalize(dir);

        XMVECTOR jitter = XMVectorSet(unit(rng), unit(rng), unit(rng), 0.0f);
        XMVECTOR vel = XMVectorScale(XMLoadFloat3(&planeVel), inheritVelocity)
                     + XMVectorScale(dir, burstSpeed)
                     + XMVectorScale(jitter, burstJitter);
        XMStoreFloat3(&f.vel, vel);

        f.angVel = { unit(rng) * maxAngularSpeed,
                     unit(rng) * maxAngularSpeed,
                     unit(rng) * maxAngularSpeed };

        XMStoreFloat4(&f.rot, planeRot);
        f.alive = true;
    }

    active = !fragments.empty();
    elapsed = 0.0f;
}

void FracturedModel::Update(float dt, float seaLevel, std::vector<XMFLOAT3>& outSplashes)
{
    if (!active) return;
    elapsed += dt;

    bool anyAlive = false;
    for (auto& f : fragments)
    {
        if (!f.alive) continue;

        f.vel.y -= gravity * dt;
        f.pos.x += f.vel.x * dt;
        f.pos.y += f.vel.y * dt;
        f.pos.z += f.vel.z * dt;

        // 角速度ぶんの回転を今の姿勢に重ねる。誤差が溜まるので毎回正規化する
        XMVECTOR rot = XMLoadFloat4(&f.rot);
        XMVECTOR delta = XMQuaternionRotationRollPitchYaw(
            f.angVel.x * dt, f.angVel.y * dt, f.angVel.z * dt);
        rot = XMQuaternionNormalize(XMQuaternionMultiply(delta, rot));
        XMStoreFloat4(&f.rot, rot);

        if (f.pos.y < seaLevel)
        {
            outSplashes.push_back(f.pos);
            f.alive = false;
            continue;
        }
        if (elapsed >= lifeTime)
        {
            f.alive = false;
            continue;
        }
        anyAlive = true;
    }

    if (!anyAlive) active = false;
}

void FracturedModel::Draw(Renderer& renderer,
                          const XMMATRIX& view, const XMMATRIX& proj,
                          ID3D11ShaderResourceView* texture, ID3D11SamplerState* sampler,
                          float modelScale)
{
    if (!active || !vertexBuffer || !indexBuffer) return;

    // 破片は厚みのない殻なので、裏面を消すと後ろから見たとき透ける
    renderer.SetBackfaceCulling(false);

    MatrixBuffer mb;
    mb.view = XMMatrixTranspose(view);
    mb.proj = XMMatrixTranspose(proj);

    for (const auto& f : fragments)
    {
        if (!f.alive) continue;

        XMMATRIX world =
            XMMatrixScaling(modelScale, modelScale, modelScale) *
            XMMatrixRotationQuaternion(XMLoadFloat4(&f.rot)) *
            XMMatrixTranslation(f.pos.x, f.pos.y, f.pos.z);
        mb.world = XMMatrixTranspose(world);

        renderer.SetMatrix(mb);
        renderer.DrawTexturedMesh(vertexBuffer, indexBuffer, f.indexCount,
                                  texture, sampler, f.startIndex);
    }

    renderer.SetBackfaceCulling(true);
}
