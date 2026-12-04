#include "Enemy.h"
#include "Collision.h"
#include <cstdlib>

void Enemy::UpdatePatrolOnly(float dt)
{
    // 巡回だけのシーンでは間隔を計算しないので、直前の値が残って進路を曲げ続けないよう消す
    separation = { 0.0f, 0.0f, 0.0f };
    UpdatePatrol(dt);
}

void Enemy::UpdateAI(float dt, const XMFLOAT3& playerPos, const XMFLOAT3& playerVel)
{
    missileFiredThisFrame = false;

    // 撃墜済みでも残弾は飛ばし続ける。
    // ここで即returnすると弾のlifeTimeが進まず、空中で静止したまま
    // 永久に残って被弾判定だけが生き続ける。
    if (isDestroyed)
    {
        UpdateBullets(dt);
        UpdateMissiles(dt, playerPos, playerVel);   // 撃墜後も飛び続ける
        return;
    }

    // クールダウンは状態に関係なく進める。
    // Attack中だけ減らすと、Searchを挟んだときに間隔が狂う
    if (fireCooldown > 0.0f) fireCooldown -= dt;
    if (missileCooldown > 0.0f) missileCooldown -= dt;

    XMVECTOR pos = XMLoadFloat3(&position);
    XMVECTOR ppos = XMLoadFloat3(&playerPos);
    XMVECTOR toPlayer = ppos - pos;
    float dist = XMVectorGetX(XMVector3Length(toPlayer));

    // 未捕捉なら sightRadius、捕捉後は loseSightRadius まで粘る
    float range = (state == EnemyState::Patrol) ? sightRadius : loseSightRadius;

    bool canSeePlayer = false;
    if (dist > 0.0001f && dist <= range)
    {
        XMVECTOR forward = XMVector3Rotate(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), rotation);
        float dot = XMVectorGetX(XMVector3Dot(forward, toPlayer / dist));
        canSeePlayer = (dot >= cosf(sightHalfAngle));
    }

    // 離脱中は自機に背を向けるので必ず視界を失う。
    // そこでSearchへ落とすとAttackとの間で発振するため、離脱中は遷移を凍結する。
    bool inBreakaway = (state == EnemyState::Attack && attackPhase == AttackPhase::Breakaway);

    if (canSeePlayer)
    {
        // Searchからの再捕捉は同じ攻撃パスの続きとして扱う。
        // ここで弾数をリセットすると、視界の出入りのたびに撃ち直せてしまう
        if (state == EnemyState::Search) state = EnemyState::Attack;
        else if (state != EnemyState::Attack) EnterAttack();
    }
    else if (state == EnemyState::Attack && !inBreakaway)
    {
        state = EnemyState::Search;
        searchTimer = 0.0f;
    }

    // 交戦中は毎フレーム記憶を更新しておく。
    // これが無いと離脱明けにSearchへ落ちたとき、古い位置へ飛んでいってしまう。
    if (state == EnemyState::Attack) lastKnownPlayerPos = playerPos;

    switch (state)
    {
    case EnemyState::Attack:
        UpdateCombat(dt, playerPos, playerVel);
        break;
    case EnemyState::Search:
        UpdateSearch(dt);
        break;
    default:
        UpdatePatrol(dt);
        break;
    }

    UpdateBullets(dt);
    UpdateMissiles(dt, playerPos, playerVel);
}

void Enemy::EnterAttack()
{
    state = EnemyState::Attack;
    attackPhase = AttackPhase::Engage;
    shotsFiredThisPass = 0;
    missilesFiredThisPass = 0;
    engageTimer = 0.0f;
    breakawayTimer = 0.0f;
}

void Enemy::EnterPatrol()
{
    state = EnemyState::Patrol;
    // 交戦中に巡回エリアから離れているので、古い目標へ引き返さないよう選び直す
    waypointInitialized = false;
    waypointTimer = 0.0f;
}

void Enemy::EngagePlayer(const XMFLOAT3& playerPos)
{
    if (isDestroyed) return;
    if (state == EnemyState::Patrol) EnterAttack();
    // 視界の外ならUpdateAIがすぐSearchへ落とすので、向かう先を今の自機の位置にしておく。
    // Searchの間も毎フレーム更新するので、古い位置へ飛んでいかない
    lastKnownPlayerPos = playerPos;
}

void Enemy::Disengage()
{
    EnterPatrol();
    fireCooldown = 0.0f;
    missileCooldown = 0.0f;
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

void Enemy::FlyToward(float dt, const XMFLOAT3& target, float turnRate, float moveSpeed)
{
    XMVECTOR pos = XMLoadFloat3(&position);
    XMVECTOR toTarget = XMLoadFloat3(&target) - pos;
    float dist = XMVectorGetX(XMVector3Length(toTarget));

    // --- 向きたい姿勢を目標方向から作る ---
    // 目標に重なっているときは今の向きを維持する（正規化でNaNを出さない）
    XMVECTOR desiredDir = (dist > 0.0001f)
        ? toTarget / dist
        : XMVector3Rotate(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), headingRotation);

    // 僚機から離れる向きを混ぜる。全状態がここを通るので、攻撃・捜索・離脱・巡回のすべてに効く
    XMVECTOR sep = XMLoadFloat3(&separation) * separationWeight;
    XMVECTOR blended = desiredDir + sep;
    if (XMVectorGetX(XMVector3LengthSq(blended)) > 1e-6f)
        desiredDir = XMVector3Normalize(blended);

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
        float maxStep = turnRate * dt;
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
    XMVECTOR newPos = pos + currentFwd * (moveSpeed * dt);
    XMStoreFloat3(&position, newPos);

    // 速度ベクトルを残す(ミサイルの比例航法が使う)。
    // 高度クランプ前の値なので、上下限に張り付いても向きが暴れない
    XMStoreFloat3(&velocity, currentFwd * moveSpeed);

    // 海に突っ込む/際限なく上昇するのを防ぐ
    position.y = (std::max)(minAltitude, (std::min)(maxAltitude, position.y));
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
    float dist = XMVectorGetX(XMVector3Length(tgt - pos));

    waypointTimer += dt;

    // 旋回半径より内側に目標が入ると永久に回り続けるので、時間切れでも選び直す
    if (dist <= waypointReachDist || waypointTimer >= waypointTimeout)
    {
        PickNewWaypoint();
        waypointTimer = 0.0f;
    }

    FlyToward(dt, currentWaypoint, patrolTurnRate, speed);
}

void Enemy::UpdateSearch(float dt)
{
    searchTimer += dt;

    FlyToward(dt, lastKnownPlayerPos, combatTurnRate, combatSpeed);

    if (searchTimer >= memoryDuration)
    {
        EnterPatrol();
    }
}

XMFLOAT3 Enemy::PredictPlayerPos(const XMFLOAT3& playerPos, const XMFLOAT3& playerVel, float dist) const
{
    // 弾が届くまでの時間だけ自機の速度で外挿する。
    // leadFactorを0にすると偏差なしの直射になる（難易度調整用）。
    float travel = (bulletSpeed > 0.0001f) ? (dist / bulletSpeed) * leadFactor : 0.0f;

    XMVECTOR predicted = XMLoadFloat3(&playerPos) + XMLoadFloat3(&playerVel) * travel;
    XMFLOAT3 result;
    XMStoreFloat3(&result, predicted);
    return result;
}

void Enemy::TryFire(const XMFLOAT3& aimPoint, float distToPlayer)
{
    // 併用型はミサイルを試したうえで機銃も撃つ。撃てるかどうかはそれぞれの射程・弾数で決まる
    if (weapon == EnemyWeapon::GunAndMissile)
        TryFireMissile(aimPoint, distToPlayer);

    if (distToPlayer > fireRange) return;
    if (fireCooldown > 0.0f) return;
    if (shotsFiredThisPass >= shotsPerPass) return;

    XMVECTOR pos = XMLoadFloat3(&position);
    XMVECTOR toAim = XMLoadFloat3(&aimPoint) - pos;
    float len = XMVectorGetX(XMVector3Length(toAim));
    if (len < 0.0001f) return;
    XMVECTOR dir = toAim / len;

    // 機首が狙点を捉えているときだけ撃つ。
    // これが無いと真横や背後へ弾が出て、機首と弾道が別方向という破綻になる。
    XMVECTOR forward = XMVector3Rotate(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), rotation);
    if (XMVectorGetX(XMVector3Dot(forward, dir)) < cosf(fireHalfAngle)) return;

    fireCooldown = fireInterval;
    shotsFiredThisPass++;

    Bullet b;
    XMStoreFloat3(&b.position, pos + dir * 1.0f);
    b.prevPosition = b.position;   // 撃った直後の判定が銃口から伸びないように
    XMStoreFloat3(&b.velocity, dir * bulletSpeed);
    b.lifeTime = 0.0f;
    b.damage = bulletDamage;
    bullets.push_back(b);
}

void Enemy::UpdateCombat(float dt, const XMFLOAT3& playerPos, const XMFLOAT3& playerVel)
{
    XMVECTOR pos = XMLoadFloat3(&position);
    XMVECTOR ppos = XMLoadFloat3(&playerPos);
    XMVECTOR toPlayer = ppos - pos;
    float dist = XMVectorGetX(XMVector3Length(toPlayer));

    if (attackPhase == AttackPhase::Engage)
    {
        engageTimer += dt;

        XMFLOAT3 aimPoint = PredictPlayerPos(playerPos, playerVel, dist);
        FlyToward(dt, aimPoint, combatTurnRate, combatSpeed);
        TryFire(aimPoint, dist);

        // 離脱条件は3つ。どれか1つでも満たしたら必ず離れる。
        //   1) 規定弾数を撃ち切った  … 本来の攻撃パスの終わり
        //   2) 近づきすぎた          … オーバーシュートと自機貫通の防止
        //   3) 撃てないまま時間切れ  … 撃てない位置で延々張り付くのを防ぐ保険
        if (shotsFiredThisPass >= shotsPerPass ||
            dist <= breakawayRange ||
            engageTimer >= engageTimeout)
        {
            attackPhase = AttackPhase::Breakaway;
            breakawayTimer = 0.0f;
        }
    }
    else // AttackPhase::Breakaway
    {
        breakawayTimer += dt;

        // 自機から見て真っ直ぐ遠ざかる方向へ抜ける。
        // 背を向けて直線的に離れるこの間が、自機側の反撃の窓になる。
        XMVECTOR awayDir = (dist > 0.0001f)
            ? -(toPlayer / dist)
            : XMVector3Rotate(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), headingRotation);

        XMFLOAT3 target;
        XMStoreFloat3(&target, pos + awayDir * 200.0f);

        FlyToward(dt, target, combatTurnRate, combatSpeed * breakawaySpeedMul);

        // 十分離れたら再突入。自機に追い回されて離れられない場合も
        // repositionTimeout で必ず攻撃へ戻し、逃げ続けるだけの状態を作らない。
        bool farEnough = (breakawayTimer >= breakawayDuration && dist >= repositionDist);
        bool timedOut = (breakawayTimer >= breakawayDuration + repositionTimeout);

        if (farEnough || timedOut)
        {
            attackPhase = AttackPhase::Engage;
            shotsFiredThisPass = 0;
            missilesFiredThisPass = 0;
            engageTimer = 0.0f;
        }
    }
}

void Enemy::UpdateBullets(float dt)
{
    for (auto& b : bullets)
    {
        b.prevPosition = b.position;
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

void Enemy::TryFireMissile(const XMFLOAT3& aimPoint, float distToPlayer)
{
    // 機銃とは別の射程・弾数で判定する。機銃の弾数で止めると、ミサイルを撃つと機銃の分が減ってしまう
    if (distToPlayer > missileFireRange) return;
    if (missileCooldown > 0.0f) return;
    if (missilesFiredThisPass >= missilesPerPass) return;
    if ((int)missiles.size() >= missileMaxInFlight) return;

    XMVECTOR pos = XMLoadFloat3(&position);
    XMVECTOR toAim = XMLoadFloat3(&aimPoint) - pos;
    float len = XMVectorGetX(XMVector3Length(toAim));
    if (len < 0.0001f) return;

    // 機首が自機の方を向いているときだけ撃つ(機銃と同じ理由)
    XMVECTOR forward = XMVector3Rotate(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), rotation);
    if (XMVectorGetX(XMVector3Dot(forward, toAim / len)) < cosf(missileFireHalfAngle)) return;

    missileCooldown = missileInterval;
    missilesFiredThisPass++;

    Missile m;
    XMStoreFloat3(&m.position, pos + forward * 2.0f);
    m.prevPosition = m.position;
    XMStoreFloat3(&m.velocity, forward * missileSpeed);   // 機首方向へ撃ち出し、あとは誘導で曲がる
    m.damage = missileDamage;
    m.targetsPlayer = true;
    missiles.push_back(m);
    missileFiredThisFrame = true;
}

void Enemy::UpdateMissiles(float dt, const XMFLOAT3& playerPos, const XMFLOAT3& playerVel)
{
    for (auto& m : missiles)
    {
        if (m.targetsPlayer && !m.evaded)
        {
            HomeMissile(m, playerPos, playerVel, missileSpeed, missileNavConstant, missileMaxLateralAccel, dt);
        }

        m.prevPosition = m.position;
        m.position.x += m.velocity.x * dt;
        m.position.y += m.velocity.y * dt;
        m.position.z += m.velocity.z * dt;
        m.lifeTime += dt;
    }

    missiles.erase(
        std::remove_if(missiles.begin(), missiles.end(),
            [this](const Missile& m) { return m.lifeTime >= missileLifeTime; }),
        missiles.end()
    );
}

bool Enemy::CheckHit(const XMFLOAT3& bulletPos, float bulletRadius) const
{
    // 長さ0の線分として扱えば「点が箱の中か」の判定になる
    float t = 0.0f;
    return IntersectSegment(bulletPos, bulletPos, bulletRadius, t);
}

bool Enemy::IntersectSegment(const XMFLOAT3& p0, const XMFLOAT3& p1, float radius, float& outT) const
{
    if (isDestroyed) return false;
    return SegmentVsOBB(p0, p1, position, rotation, halfExtent, radius, outT);
}
