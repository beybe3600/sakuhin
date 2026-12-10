#include "ExhaustCone.h"
#include <vector>
#include <cmath>
#include <algorithm>

ExhaustCone::~ExhaustCone()
{
    if (vertexBuffer) vertexBuffer->Release();
    if (indexBuffer)  indexBuffer->Release();
}

bool ExhaustCone::Create(Renderer& renderer)
{
    // --- 円錐メッシュを生成する ---
    // 半径1・長さ1で作り、実寸はworld行列のスケールで決める。
    // ノズル側の円がz=0、先端がz=-1。機体の回転を掛ければ後方へ伸びる。
    //
    // 頂点は共有せず、三角形ごとに3頂点を持たせる。
    // 先端のUVを三角形ごとに変えたいので、共有すると円周方向のUVが破綻するため。
    const int segments = 12;

    std::vector<Renderer::ModelVertex> verts;
    std::vector<uint32_t> idx;
    verts.reserve(segments * 3);
    idx.reserve(segments * 3);

    for (int i = 0; i < segments; i++)
    {
        float a0 = (XM_2PI / segments) * i;
        float a1 = (XM_2PI / segments) * (i + 1);
        float v0 = (float)i / (float)segments;
        float v1 = (float)(i + 1) / (float)segments;

        // uv.x が長さ方向(0=ノズル, 1=先端)、uv.y が円周方向
        Renderer::ModelVertex ring0{ { cosf(a0), sinf(a0), 0.0f }, { 0.0f, v0 } };
        Renderer::ModelVertex ring1{ { cosf(a1), sinf(a1), 0.0f }, { 0.0f, v1 } };
        Renderer::ModelVertex apex{ { 0.0f, 0.0f, -1.0f }, { 1.0f, (v0 + v1) * 0.5f } };

        uint32_t base = (uint32_t)verts.size();
        verts.push_back(ring0);
        verts.push_back(ring1);
        verts.push_back(apex);

        idx.push_back(base + 0);
        idx.push_back(base + 1);
        idx.push_back(base + 2);
    }

    indexCount = (UINT)idx.size();

    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_DEFAULT;
    vbd.ByteWidth = (UINT)(sizeof(Renderer::ModelVertex) * verts.size());
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit{ verts.data() };
    if (FAILED(renderer.device->CreateBuffer(&vbd, &vinit, &vertexBuffer)))
        return false;

    D3D11_BUFFER_DESC ibd{};
    ibd.Usage = D3D11_USAGE_DEFAULT;
    ibd.ByteWidth = (UINT)(sizeof(uint32_t) * idx.size());
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit{ idx.data() };
    if (FAILED(renderer.device->CreateBuffer(&ibd, &iinit, &indexBuffer)))
        return false;

    return true;
}

void ExhaustCone::Update(ExhaustState& s, float dt, float throttle) const
{
    s.elapsed += dt;

    if (throttle < 0.0f) throttle = 0.0f;
    if (throttle > 1.0f) throttle = 1.0f;

    // 入力をそのまま長さにすると、押すたびに炎が飛び出して引っ込む。
    // エンジンの回転のようにspoolを遅れて追わせ、消えている状態からは少し待ってから点ける
    const bool lit = s.spool > 0.001f;
    if (throttle > s.spool)
    {
        // 炎が残っているうちの押し直しは待たずに再び上げる
        if (!lit) s.startHoldTime += dt;
        if (lit || s.startHoldTime >= startDelay)
        {
            float rate = (spoolUpTime > 0.0f) ? dt / spoolUpTime : 1.0f;
            s.spool = (std::min)(throttle, s.spool + rate);
        }
    }
    else
    {
        s.startHoldTime = 0.0f;
        float rate = (spoolDownTime > 0.0f) ? dt / spoolDownTime : 1.0f;
        s.spool = (std::max)(throttle, s.spool - rate);
    }
    // 出始めを特にゆっくりにする
    float eased = s.spool * s.spool * (3.0f - 2.0f * s.spool);

    // 長さはプロジェクト共通のフレームレート非依存な指数補間で寄せる
    float targetLength = idleLength + (boostLength - idleLength) * eased;
    s.currentLength += (targetLength - s.currentLength) * (1.0f - expf(-lengthSmooth * dt));
}

float ExhaustCone::GetBoostAmount(const ExhaustState& s) const
{
    // 通常時とブースト時の長さが同じだと割れないので、伸び具合は0とみなす
    float range = boostLength - idleLength;
    if (range <= 0.001f) return 0.0f;
    float t = (s.currentLength - idleLength) / range;
    return (std::max)(0.0f, (std::min)(1.0f, t));
}

void ExhaustCone::Draw(Renderer& renderer, const ExhaustState& s,
                       const XMFLOAT3* nozzles, int nozzleCount,
                       XMVECTOR planeRotation,
                       const XMMATRIX& view, const XMMATRIX& proj) const
{
    if (!vertexBuffer || !indexBuffer || nozzleCount <= 0) return;

    // 長さ0付近では円錐が潰れてノズルに円盤が残るので、短いうちは明るさごと落とす。
    // 急に消すとブースト開始時にパッと現れるため、長さに合わせて0から上げる
    float fade = (fadeInLength > 0.0f) ? s.currentLength / fadeInLength : 1.0f;
    if (fade > 1.0f) fade = 1.0f;
    if (fade <= 0.001f) return;

    XMMATRIX rot = XMMatrixRotationQuaternion(planeRotation);

    for (int i = 0; i < nozzleCount; i++)
    {
        // ノズルごとに位相をずらし、3基が揃って点滅しないようにする
        float phase = s.flickerPhase + (float)i * 2.1f;
        float flicker = 1.0f
            + sinf(s.elapsed * flickerSpeed + phase) * flickerAmount
            + sinf(s.elapsed * (flickerSpeed * 1.8f) + phase * 2.0f) * (flickerAmount * 0.5f);

        MatrixBuffer mb;
        mb.world = XMMatrixTranspose(
            XMMatrixScaling(radius, radius, s.currentLength * flicker) * rot *
            XMMatrixTranslation(nozzles[i].x, nozzles[i].y, nozzles[i].z));
        mb.view = XMMatrixTranspose(view);
        mb.proj = XMMatrixTranspose(proj);
        renderer.SetMatrix(mb);

        // テクスチャは使わず、シェーダーの色だけで塗る
        renderer.DrawTintedMesh(vertexBuffer, indexBuffer, indexCount,
                                nullptr, nullptr,
                                colorNear, colorFar, intensity * fade);
    }
}
