#include "Enemy.h"
#include <cstdlib>

void Enemy::Update(float dt)
{
    UpdatePatrol(dt);
}

void Enemy::UpdateAI(float dt, const XMFLOAT3& playerPos)
{
    if (isDestroyed) return;

    XMVECTOR pos = XMLoadFloat3(&position);
    XMVECTOR ppos = XMLoadFloat3(&playerPos);
    XMVECTOR toPlayer = ppos - pos;
    float dist = XMVectorGetX(XMVector3Length(toPlayer));

    XMVECTOR forward = XMVector3Rotate(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), rotation);

    bool canSeePlayer = false;
    if (dist > 0.0001f && dist <= sightRadius)
    {
        XMVECTOR dirToPlayer = XMVector3Normalize(toPlayer);
        float dot = XMVectorGetX(XMVector3Dot(forward, dirToPlayer));
        float angleCos = cosf(sightHalfAngle);
        if (dot >= angleCos)
        {
            canSeePlayer = true;
        }
    }

    if (state == EnemyState::Attack)
    {
        if (dist > loseSightRadius)
        {
            state = EnemyState::Patrol;
        }
    }
    else
    {
        if (canSeePlayer)
        {
            state = EnemyState::Attack;
        }
    }

    if (state == EnemyState::Attack)
    {
        UpdateAttack(dt, playerPos);
    }
    else
    {
        UpdatePatrol(dt);
    }

    UpdateBullets(dt);
}

void Enemy::PickNewWaypoint()
{
    // -1.0〜1.0のランダム値を作るヘルパー
    auto randRange = []() { return (rand() / (float)RAND_MAX) * 2.0f - 1.0f; };

    currentWaypoint.x = patrolCenter.x + randRange() * patrolRadiusXZ;
    currentWaypoint.y = patrolCenter.y + randRange() * patrolRadiusY;
    currentWaypoint.z = patrolCenter.z + randRange() * patrolRadiusXZ;
}

void Enemy::UpdatePatrol(float dt)
{
    if (!waypointInitialized)
    {
        PickNewWaypoint();
        waypointInitialized = true;
    }

    XMVECTOR pos = XMLoadFloat3(&position);
    XMVECTOR tgt = XMLoadFloat3(&currentWaypoint);
    XMVECTOR toTarget = tgt - pos;
    float dist = XMVectorGetX(XMVector3Length(toTarget));

    if (dist <= waypointReachDist)
    {
        PickNewWaypoint();
        return;
    }

    XMVECTOR dir = XMVector3Normalize(toTarget);
    float moveAmount = speed * dt;
    XMVECTOR newPos = pos + dir * moveAmount;
    XMStoreFloat3(&position, newPos);

    XMFLOAT3 dirF;
    XMStoreFloat3(&dirF, dir);
    float yaw = atan2f(dirF.x, dirF.z);

    // 上下方向も少しピッチさせると、より自然な旋回に見える(任意)
    float horizLen = sqrtf(dirF.x * dirF.x + dirF.z * dirF.z);
    float pitch = -atan2f(dirF.y, horizLen);

    rotation = XMQuaternionRotationRollPitchYaw(pitch, yaw, 0.0f);
}

void Enemy::UpdateAttack(float dt, const XMFLOAT3& playerPos)
{
    XMVECTOR pos = XMLoadFloat3(&position);
    XMVECTOR ppos = XMLoadFloat3(&playerPos);
    XMVECTOR dir = XMVector3Normalize(ppos - pos);

    XMFLOAT3 dirF;
    XMStoreFloat3(&dirF, dir);
    float targetYaw = atan2f(dirF.x, dirF.z);
    XMVECTOR targetRot = XMQuaternionRotationRollPitchYaw(0.0f, targetYaw, 0.0f);

    float t = 1.0f - expf(-turnSpeed * dt);
    rotation = XMQuaternionSlerp(rotation, targetRot, t);
    rotation = XMQuaternionNormalize(rotation);

    fireCooldown -= dt;
    if (fireCooldown <= 0.0f)
    {
        fireCooldown = fireInterval;

        XMVECTOR muzzle = pos + dir * 1.0f;
        Bullet b;
        XMStoreFloat3(&b.position, muzzle);
        XMVECTOR vel = dir * bulletSpeed;
        XMStoreFloat3(&b.velocity, vel);
        b.lifeTime = 0.0f;
        b.damage = bulletDamage;
        bullets.push_back(b);
    }
}

void Enemy::UpdateBullets(float dt)
{
    for (auto& b : bullets)
    {
        b.position.x += b.velocity.x * dt;
        b.position.y += b.velocity.y * dt;
        b.position.z += b.velocity.z * dt;
        b.lifeTime += dt;
    }

    bullets.erase(
        std::remove_if(bullets.begin(), bullets.end(),
            [this](const Bullet& b) { return b.lifeTime >= bulletLifeTime; }),
        bullets.end()
    );
}

bool Enemy::CheckHit(const XMFLOAT3& bulletPos, float bulletRadius) const
{
    if (isDestroyed) return false;
    XMVECTOR bulletPosV = XMLoadFloat3(&bulletPos);
    XMVECTOR enemyPosV = XMLoadFloat3(&position);
    XMVECTOR relative = bulletPosV - enemyPosV;
    XMVECTOR invRotation = XMQuaternionInverse(rotation);
    XMVECTOR localPos = XMVector3Rotate(relative, invRotation);
    XMFLOAT3 local;
    XMStoreFloat3(&local, localPos);
    return (fabsf(local.x) <= halfExtent.x + bulletRadius) &&
        (fabsf(local.y) <= halfExtent.y + bulletRadius) &&
        (fabsf(local.z) <= halfExtent.z + bulletRadius);
}