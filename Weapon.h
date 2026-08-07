#pragma once
#include <DirectXMath.h>
#include <vector>
#include "Enemy.h" // ★敵情報を参照するために追加
using namespace DirectX;

struct Bullet
{
    XMFLOAT3 position;
    XMFLOAT3 velocity;  // 方向×速度
    float lifeTime = 0.0f;
    int damage = 1;
};

class Weapon
{
public:
    // dt: デルタタイム, triggerHeld: 左クリックが押されているか,
    // origins: 発射位置のリスト, forwardDir: 発射方向, enemies: ホーミング対象候補
    void Update(float dt, bool triggerHeld, const std::vector<XMFLOAT3>& origins,
        XMVECTOR forwardDir, const std::vector<Enemy>& enemies);

    const std::vector<Bullet>& GetBullets() const { return bullets; }
    void RemoveBulletAt(size_t index);

private:
    void Fire(const std::vector<XMFLOAT3>& origins, XMVECTOR forwardDir);
    void UpdateMovement(float dt, const std::vector<Enemy>& enemies);

    std::vector<Bullet> bullets;
    float fireCooldown = 0.0f;
    float fireInterval = 0.12f;
    float bulletSpeed = 60.0f;
    float bulletLifeTime = 3.0f;
    int bulletDamage = 1;
    // ===== ホーミング関連パラメータ =====
    float homingRadius = 15.0f;            // この距離以内の敵をロックオン対象にする
    float homingTurnRate = XM_PI * 1.0f;   // 1秒あたり最大何ラジアン曲がれるか(大きいほど強くホーミングする)
};