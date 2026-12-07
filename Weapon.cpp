#include "Weapon.h"
#include <algorithm>

void Weapon::Update(float dt, bool triggerHeld, const std::vector<XMFLOAT3>& origins,
    XMVECTOR forwardDir, const std::vector<Enemy>& enemies)
{
    if (fireCooldown > 0.0f) fireCooldown -= dt;

    firedThisFrame = false;
    if (triggerHeld && fireCooldown <= 0.0f)
    {
        Fire(origins, forwardDir);
        fireCooldown = fireInterval;
        firedThisFrame = true;
    }

    UpdateMovement(dt, enemies);

    bullets.erase(
        std::remove_if(bullets.begin(), bullets.end(),
            [this](const Bullet& b) { return b.lifeTime >= bulletLifeTime; }),
        bullets.end()
    );
}

void Weapon::Fire(const std::vector<XMFLOAT3>& origins, XMVECTOR forwardDir)
{
    XMFLOAT3 dir;
    XMStoreFloat3(&dir, XMVector3Normalize(forwardDir));

    for (const auto& origin : origins)
    {
        Bullet b;
        b.position = origin;
        b.prevPosition = origin;   // 撃った直後の判定が銃口から伸びないように
        b.velocity = { dir.x * bulletSpeed, dir.y * bulletSpeed, dir.z * bulletSpeed };
        b.lifeTime = 0.0f;
        b.damage = bulletDamage; // 追加
        bullets.push_back(b);
    }
}

void Weapon::UpdateMovement(float dt, const std::vector<Enemy>& enemies)
{
    for (auto& b : bullets)
    {
        XMVECTOR bulletPos = XMLoadFloat3(&b.position);
        XMVECTOR velV = XMLoadFloat3(&b.velocity);
        float speed = XMVectorGetX(XMVector3Length(velV));

        // --- 検知範囲内で最も近い敵を探す ---
        const Enemy* target = nullptr;
        float nearestDistSq = homingRadius * homingRadius;

        XMVECTOR moveDir = XMVector3Normalize(velV);
        for (const auto& e : enemies)
        {
            if (e.isDestroyed) continue;

            XMVECTOR enemyPos = XMLoadFloat3(&e.position);
            XMVECTOR diff = enemyPos - bulletPos;
            // 通り過ぎた敵(弾の後ろ)は追わない。強い追尾でUターンして戻るのを防ぐ
            if (XMVectorGetX(XMVector3Dot(diff, moveDir)) <= 0.0f) continue;
            float distSq = XMVectorGetX(XMVector3LengthSq(diff));

            if (distSq < nearestDistSq)
            {
                nearestDistSq = distSq;
                target = &e;
            }
        }

        // --- ターゲットがいれば、進行方向を少しだけ曲げる ---
        if (target && speed > 0.0001f)
        {
            XMVECTOR targetPos = XMLoadFloat3(&target->position);
            XMVECTOR desiredDir = XMVector3Normalize(targetPos - bulletPos);
            XMVECTOR currentDir = XMVector3Normalize(velV);

            float cosAngle = XMVectorGetX(XMVector3Dot(currentDir, desiredDir));
            cosAngle = (std::max)(-1.0f, (std::min)(1.0f, cosAngle));
            float angle = acosf(cosAngle);

            float maxStep = homingTurnRate * dt;

            XMVECTOR newDir;
            if (angle > 0.0001f)
            {
                float t = (std::min)(1.0f, maxStep / angle);
                newDir = XMVector3Normalize(XMVectorLerp(currentDir, desiredDir, t));
            }
            else
            {
                newDir = currentDir;
            }

            velV = newDir * speed; // 速さは変えず、向きだけ更新
            XMStoreFloat3(&b.velocity, velV);
        }

        // --- 移動 ---
        b.prevPosition = b.position;
        b.position.x += b.velocity.x * dt;
        b.position.y += b.velocity.y * dt;
        b.position.z += b.velocity.z * dt;
        b.lifeTime += dt;
    }
}

void Weapon::RemoveBulletAt(size_t index)
{
    if (index < bullets.size())
    {
        bullets.erase(bullets.begin() + index);
    }
}