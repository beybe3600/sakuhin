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

void Enemy::UpdateBank(float dt, float targetBank)
{
    // バンク自体も一拍遅れて追従させる
    float t = 1.0f - expf(-bankSmooth * dt);
    currentBank += (targetBank - currentBank) * t;

    // 自機と同じ合成順（ロールを機体ローカル軸として先に適用）
    XMVECTOR bankQuat = XMQuaternionRotationRollPitchYaw(0.0f, 0.0f, currentBank);
    rotation = XMQuaternionMultiply(bankQuat, headingRotation);
    rotation = XMQuaternionNormalize(rotation);
}

void Enemy::UpdatePatrol(float dt)
{
    if (!waypointInitialized)
    {
        PickNewWaypoint();
        waypointInitialized = true;
        waypointTimer = 0.0f;
    }

    XMVECTOR pos = XMLoadFloat3(&position);
    XMVECTOR tgt = XMLoadFloat3(&currentWaypoint);
    XMVECTOR toTarget = tgt - pos;
    float dist = XMVectorGetX(XMVector3Length(toTarget));

    waypointTimer += dt;

    // 旋回半径より内側に目標が入ると永久に回り続けるので、時間切れでも選び直す
    if (dist <= waypointReachDist || waypointTimer >= waypointTimeout)
    {
        PickNewWaypoint();
        waypointTimer = 0.0f;
        tgt = XMLoadFloat3(&currentWaypoint);
        toTarget = tgt - pos;
    }

    // --- 向きたい姿勢を目標方向から作る ---
    XMVECTOR desiredDir = XMVector3Normalize(toTarget);
    XMFLOAT3 dirF;
    XMStoreFloat3(&dirF, desiredDir);

    float desiredYaw = atan2f(dirF.x, dirF.z);
    float horizLen = sqrtf(dirF.x * dirF.x + dirF.z * dirF.z);
    float desiredPitch = -atan2f(dirF.y, horizLen);
    XMVECTOR desiredRotation = XMQuaternionRotationRollPitchYaw(desiredPitch, desiredYaw, 0.0f);

    if (!headingInitialized)
    {
        headingRotation = desiredRotation; // 初回だけ即座に向ける
        headingInitialized = true;
    }

    // --- 旋回速度に上限をかけて追従させる（これが慣性になる）---
    XMVECTOR currentFwd = XMVector3Rotate(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), headingRotation);
    float cosAngle = XMVectorGetX(XMVector3Dot(currentFwd, desiredDir));
    cosAngle = (std::max)(-1.0f, (std::min)(1.0f, cosAngle));
    float angle = acosf(cosAngle);

    if (angle > 0.0001f)
    {
        float maxStep = patrolTurnRate * dt;
        float t = (std::min)(1.0f, maxStep / angle);
        headingRotation = XMQuaternionSlerp(headingRotation, desiredRotation, t);
        headingRotation = XMQuaternionNormalize(headingRotation);
        currentFwd = XMVector3Rotate(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), headingRotation);
    }

    // --- 進路のズレに応じて機体を傾ける ---
    XMFLOAT3 fwdF;
    XMStoreFloat3(&fwdF, currentFwd);
    float currentYaw = atan2f(fwdF.x, fwdF.z);

    float yawDiff = desiredYaw - currentYaw;
    while (yawDiff > XM_PI)  yawDiff -= XM_2PI;   // -π～πに収める
    while (yawDiff < -XM_PI) yawDiff += XM_2PI;

    float targetBank = -yawDiff * bankPerRadian;  // 右へ曲がるときは右へ傾く
    targetBank = (std::max)(-maxBankAngle, (std::min)(maxBankAngle, targetBank));
    UpdateBank(dt, targetBank);

    // --- 移動は「今向いている方向」へ。目標へ直行しないので進路が弧を描く ---
    XMVECTOR newPos = pos + currentFwd * (speed * dt);
    XMStoreFloat3(&position, newPos);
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

    // 巡回と同じ headingRotation を回す。
    // これを介さないと Attack→Patrol に戻った瞬間に姿勢が飛ぶ。
    float t = 1.0f - expf(-turnSpeed * dt);
    headingRotation = XMQuaternionSlerp(headingRotation, targetRot, t);
    headingRotation = XMQuaternionNormalize(headingRotation);
    headingInitialized = true;

    UpdateBank(dt, 0.0f); // 攻撃中は水平に構える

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