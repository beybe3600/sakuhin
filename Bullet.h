#pragma once
#include <DirectXMath.h>
using namespace DirectX;

struct Bullet
{
    XMFLOAT3 position;
    XMFLOAT3 velocity;  // 方向×速度
    // 前フレームの位置。当たり判定はこことpositionを結んだ線分で行う(速い弾の擦り抜け対策)
    XMFLOAT3 prevPosition = { 0.0f, 0.0f, 0.0f };
    float lifeTime = 0.0f;
    int damage = 1;
};