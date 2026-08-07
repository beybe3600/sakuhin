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

    // 追加：耐久値
    int hp = 10;
    int maxHp = 100;

    void Update(float dt);
    bool CheckHit(const XMFLOAT3& bulletPos, float bulletRadius) const;

    // 追加：ダメージを受ける処理。HPが尽きたらisDestroyedをtrueにする
    void TakeDamage(int amount)
    {
        if (isDestroyed) return;

        hp -= amount;
        if (hp <= 0)
        {
            hp = 0;
            isDestroyed = true;
        }
    }

private:
    bool movingToEnd = true;
};