#pragma once
#include <DirectXMath.h>
using namespace DirectX;

class Enemy
{
public:
    XMFLOAT3 position = { 0.0f, 0.0f, 0.0f };
    XMVECTOR rotation = XMQuaternionIdentity();

    XMFLOAT3 patrolStart = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 patrolEnd = { 0.0f, 0.0f, 0.0f };
    float speed = 3.0f;

    bool isDestroyed = false;

    // 当たり判定用の半径サイズ（機体の幅/高さ/奥行きの半分）
    XMFLOAT3 halfExtent = { 3.4f, 1.0f, 2.7f };

    void Update(float dt);
    bool CheckHit(const XMFLOAT3& bulletPos, float bulletRadius) const;

private:
    bool movingToEnd = true;
};