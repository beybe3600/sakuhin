#pragma once
#include <DirectXMath.h>
#include <vector>
#include "Bullet.h"   // Bullet‚Ì’è‹`‚ð‚±‚±‚©‚çŽæ“¾
#include "Enemy.h"
using namespace DirectX;

class Weapon
{
public:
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
    float homingRadius = 15.0f;
    float homingTurnRate = XM_PI * 1.0f;
};