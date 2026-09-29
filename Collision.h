#pragma once
#include <DirectXMath.h>
#include <cmath>

// 当たり判定の数学だけを置く。ゲームの型(Enemy等)は知らない。
// 弾は1フレームで箱の厚みより長く進むことがあるので、点ではなく
// 「前フレームの位置→今の位置」の線分で判定する。

// 線分p0→p1と、回転した箱(OBB)の交差判定。箱はradiusぶん膨らませる。
// 当たったら、線分が箱に入った点の割合をoutTに入れる(0=p0, 1=p1)。
// p0がすでに箱の中ならoutT=0。p0==p1なら「点が箱の中か」の判定になる。
inline bool SegmentVsOBB(const DirectX::XMFLOAT3& p0, const DirectX::XMFLOAT3& p1,
                         const DirectX::XMFLOAT3& center, DirectX::FXMVECTOR rotation,
                         const DirectX::XMFLOAT3& halfExtent, float radius, float& outT)
{
    using namespace DirectX;

    // 箱の回転を戻して、軸に沿った箱と線分の判定に置き換える
    const XMVECTOR c = XMLoadFloat3(&center);
    const XMVECTOR inv = XMQuaternionInverse(rotation);
    XMFLOAT3 a, b;
    XMStoreFloat3(&a, XMVector3Rotate(XMLoadFloat3(&p0) - c, inv));
    XMStoreFloat3(&b, XMVector3Rotate(XMLoadFloat3(&p1) - c, inv));

    const float start[3] = { a.x, a.y, a.z };
    const float delta[3] = { b.x - a.x, b.y - a.y, b.z - a.z };
    const float half[3]  = { halfExtent.x + radius, halfExtent.y + radius, halfExtent.z + radius };

    // スラブ法。軸ごとに「線分が板の間にいる区間」を求め、3軸の共通部分を取る
    float tEnter = 0.0f;
    float tExit  = 1.0f;
    for (int i = 0; i < 3; i++)
    {
        if (fabsf(delta[i]) < 1e-6f)
        {
            // この軸には動いていない。最初から板の外なら当たらない
            if (fabsf(start[i]) > half[i]) return false;
            continue;
        }
        float t0 = (-half[i] - start[i]) / delta[i];
        float t1 = ( half[i] - start[i]) / delta[i];
        if (t0 > t1) { float tmp = t0; t0 = t1; t1 = tmp; }
        if (t0 > tEnter) tEnter = t0;
        if (t1 < tExit)  tExit  = t1;
        if (tEnter > tExit) return false;
    }

    outT = tEnter;
    return true;
}

// 線分p0→p1と球の交差判定。線分上で球の中心に最も近い点が半径以内なら当たり。
// 当たったら最も近い点の割合をoutTに入れる。
inline bool SegmentVsSphere(const DirectX::XMFLOAT3& p0, const DirectX::XMFLOAT3& p1,
                            const DirectX::XMFLOAT3& center, float radius, float& outT)
{
    using namespace DirectX;

    const XMVECTOR a = XMLoadFloat3(&p0);
    const XMVECTOR d = XMLoadFloat3(&p1) - a;
    const XMVECTOR toCenter = XMLoadFloat3(&center) - a;

    const float lenSq = XMVectorGetX(XMVector3LengthSq(d));
    float t = 0.0f;
    if (lenSq > 1e-12f)
    {
        t = XMVectorGetX(XMVector3Dot(toCenter, d)) / lenSq;
        t = (t < 0.0f) ? 0.0f : (t > 1.0f ? 1.0f : t);
    }

    const XMVECTOR closest = a + d * t;
    const float distSq = XMVectorGetX(XMVector3LengthSq(XMLoadFloat3(&center) - closest));
    if (distSq > radius * radius) return false;

    outT = t;
    return true;
}

// 線分上の割合tの位置
inline DirectX::XMFLOAT3 LerpPoint(const DirectX::XMFLOAT3& p0, const DirectX::XMFLOAT3& p1, float t)
{
    return { p0.x + (p1.x - p0.x) * t,
             p0.y + (p1.y - p0.y) * t,
             p0.z + (p1.z - p0.z) * t };
}
