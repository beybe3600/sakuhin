#include "Missile.h"
#include <algorithm>

bool MissileLauncher::IsTrackable(const std::vector<Enemy>& enemies, int index,
                                  XMVECTOR selfPos, XMVECTOR forward,
                                  float range, float halfAngle) const
{
    if (index < 0 || index >= (int)enemies.size()) return false;

    const Enemy& e = enemies[index];
    if (e.isDestroyed) return false;

    XMVECTOR toEnemy = XMLoadFloat3(&e.position) - selfPos;
    float dist = XMVectorGetX(XMVector3Length(toEnemy));
    if (dist > range || dist < 0.0001f) return false;

    // 「近づくと自動でロック」だけだと真後ろの敵まで拾ってしまい、
    // 撃ったミサイルが自機の後方へUターンしていく。前方コーンで縛る。
    float cosAngle = XMVectorGetX(XMVector3Dot(toEnemy / dist, forward));
    cosAngle = (std::max)(-1.0f, (std::min)(1.0f, cosAngle));
    return acosf(cosAngle) <= halfAngle;
}

int MissileLauncher::FindTarget(const std::vector<Enemy>& enemies,
                                XMVECTOR selfPos, XMVECTOR forward) const
{
    int best = -1;
    float bestAngle = lockHalfAngle;

    for (int i = 0; i < (int)enemies.size(); i++)
    {
        if (!IsTrackable(enemies, i, selfPos, forward, lockRange, lockHalfAngle)) continue;

        XMVECTOR toEnemy = XMLoadFloat3(&enemies[i].position) - selfPos;
        XMVECTOR dir = XMVector3Normalize(toEnemy);
        float cosAngle = XMVectorGetX(XMVector3Dot(dir, forward));
        cosAngle = (std::max)(-1.0f, (std::min)(1.0f, cosAngle));
        float angle = acosf(cosAngle);

        // 距離ではなく角度で選ぶ。狙っている方の敵が掴まれる
        if (angle < bestAngle)
        {
            bestAngle = angle;
            best = i;
        }
    }
    return best;
}

void MissileLauncher::UpdateLockOn(float dt, const XMFLOAT3& selfPos, XMVECTOR forwardDir,
                                   const std::vector<Enemy>& enemies)
{
    XMVECTOR selfPosV = XMLoadFloat3(&selfPos);
    XMVECTOR forward = XMVector3Normalize(forwardDir);

    // 掴んでいる相手を優先して維持する。
    // 毎フレーム選び直すと、敵が2機いるだけで対象が入れ替わって進行度が溜まらない。
    // 維持の条件は取得より広くしてある(Enemyのsight/loseSightと同じヒステリシス)。
    if (lockTargetIndex >= 0 &&
        !IsTrackable(enemies, lockTargetIndex, selfPosV, forward, loseLockRange, loseLockHalfAngle))
    {
        lockTargetIndex = -1;
    }

    if (lockTargetIndex < 0)
    {
        lockTargetIndex = FindTarget(enemies, selfPosV, forward);
    }

    if (lockTargetIndex < 0)
    {
        // 対象を失っても進行度は徐々に戻す。即0にすると再取得の体感が硬い
        lockTimer = (std::max)(0.0f, lockTimer - lockDecayRate * dt);
        lockState = LockState::None;
        return;
    }

    // 別の敵へ乗り換えたら進行度は捨てる。
    // 同じ敵を捉え直した場合は、上の減衰で目減りしたぶんだけを引き継ぐ。
    if (lockTargetIndex != lockTimerOwner)
    {
        lockTimer = 0.0f;
        lockTimerOwner = lockTargetIndex;
    }

    lockTimer = (std::min)(lockTime, lockTimer + dt);
    lockState = (lockTimer >= lockTime) ? LockState::Locked : LockState::Acquiring;
}

void MissileLauncher::TryFire(bool triggerPressed, const std::vector<XMFLOAT3>& origins,
                              XMVECTOR forwardDir)
{
    if (!triggerPressed) return;
    if (fireCooldown > 0.0f) return;
    if (origins.empty()) return;

    // 残っているパイロンを左右交互に探す。両方空なら撃てない
    int slot = -1;
    for (int n = 0; n < hardpointCount; n++)
    {
        int i = (hardpointIndex + n) % hardpointCount;
        if (hardpointLoaded[i] && i < (int)origins.size()) { slot = i; break; }
    }
    if (slot < 0) return;

    XMFLOAT3 dir;
    XMStoreFloat3(&dir, XMVector3Normalize(forwardDir));

    Missile m;
    // 搭載表示に使ったのと同じ座標から出す。ずれていると発射の瞬間に瞬間移動して見える
    m.position = origins[slot];
    m.prevPosition = m.position;
    m.velocity = { dir.x * missileSpeed, dir.y * missileSpeed, dir.z * missileSpeed };

    // ロックしきっていなければ無誘導。まっすぐ飛ぶだけなので当たらない
    m.targetIndex = (lockState == LockState::Locked) ? lockTargetIndex : -1;
    m.damage = missileDamage;
    missiles.push_back(m);

    hardpointLoaded[slot] = false;   // 翼下から消える
    hardpointIndex = slot + 1;
    fireCooldown = fireInterval;

    // 発射してもロックは解除しない。解除すると連射のたびに再ロックを待たされる
}

void MissileLauncher::Home(Missile& m, const Enemy& target, float dt) const
{
    XMVECTOR pos = XMLoadFloat3(&m.position);
    XMVECTOR vel = XMLoadFloat3(&m.velocity);
    XMVECTOR targetPos = XMLoadFloat3(&target.position);
    XMVECTOR targetVel = XMLoadFloat3(&target.velocity);

    XMVECTOR toTarget = targetPos - pos;          // 視線ベクトル
    XMVECTOR relativeVel = targetVel - vel;       // 相対速度
    float distSq = XMVectorGetX(XMVector3LengthSq(toTarget));
    if (distSq < 0.0001f) return;

    // --- 比例航法 ---
    // 視線の回転角速度に比例した横加速度をかける。
    // 目標を「今いる場所」ではなく「向かっている先」へ追い込むので、
    // 単純追尾のように後ろを追いかけ回さず滑らかに回り込む。
    XMVECTOR losRate = XMVector3Cross(toTarget, relativeVel) / distSq;
    XMVECTOR accel = XMVector3Cross(losRate, vel) * navConstant;

    // 横加速度の上限がミサイルの旋回性能そのもの。
    // 曲がりきれないと行き過ぎ、大きく回り込んでから再突入する
    float accelLen = XMVectorGetX(XMVector3Length(accel));
    if (accelLen > maxLateralAccel)
    {
        accel = accel * (maxLateralAccel / accelLen);
    }

    vel = vel + accel * dt;

    // 横加速度なので本来speedは変わらない。数値誤差で速度が育つのを防ぐ
    vel = XMVector3Normalize(vel) * missileSpeed;
    XMStoreFloat3(&m.velocity, vel);
}

void MissileLauncher::UpdateMissiles(float dt, const std::vector<Enemy>& enemies)
{
    if (fireCooldown > 0.0f) fireCooldown -= dt;

    // 再装填。空きがあるときだけ時間が進み、reloadTimeごとに1発ずつ翼下へ戻る
    int emptySlot = -1;
    for (int i = 0; i < hardpointCount; i++)
    {
        if (!hardpointLoaded[i]) { emptySlot = i; break; }
    }
    if (emptySlot < 0)
    {
        reloadTimer = 0.0f;
    }
    else
    {
        reloadTimer += dt;
        if (reloadTimer >= reloadTime)
        {
            reloadTimer = 0.0f;
            hardpointLoaded[emptySlot] = true;
        }
    }

    for (auto& m : missiles)
    {
        if (m.targetIndex >= 0)
        {
            if (m.targetIndex >= (int)enemies.size() || enemies[m.targetIndex].isDestroyed)
            {
                // 機銃など別の手段で先に落とされた場合。
                // その場で消すと爆発演出が無い今は唐突なので、誘導だけ切って直進させ、
                // 寿命で自然に消えるようにする。
                m.targetIndex = -1;
            }
            else
            {
                Home(m, enemies[m.targetIndex], dt);
            }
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

void MissileLauncher::AbortAcquiring()
{
    if (lockState == LockState::Acquiring)
    {
        ClearLock();
    }
}

void MissileLauncher::ClearLock()
{
    lockState = LockState::None;
    lockTargetIndex = -1;
    lockTimer = 0.0f;
    lockTimerOwner = -1;
}

int MissileLauncher::GetRemaining() const
{
    int n = 0;
    for (int i = 0; i < hardpointCount; i++)
    {
        if (hardpointLoaded[i]) n++;
    }
    return n;
}

void MissileLauncher::RemoveMissileAt(size_t index)
{
    if (index < missiles.size())
    {
        missiles.erase(missiles.begin() + index);
    }
}
