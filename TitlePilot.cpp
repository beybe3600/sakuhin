#include "TitlePilot.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace
{
    float Saturate(float v) { return (std::max)(0.0f, (std::min)(1.0f, v)); }

    float Dot(const XMFLOAT3& a, const XMFLOAT3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

    XMFLOAT3 Normalized(const XMFLOAT3& v, const XMFLOAT3& fallback)
    {
        const float len = sqrtf(Dot(v, v));
        if (len < 1.0e-4f) return fallback;
        return { v.x / len, v.y / len, v.z / len };
    }

    XMFLOAT3 Lerp3(const XMFLOAT3& a, const XMFLOAT3& b, float t)
    {
        return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
    }
}

void TitlePilot::Reset()
{
    state = TitlePilotState::Cruise;
    stateBeforeEvade = TitlePilotState::Cruise;
    stateTimer = 0.0f;
    target = -1;
    targetTimer = 0.0f;
    retargetTimer = 0.0f;
    burstTimer = 0.0f;
    breakDir = { 0.0f, 0.0f, 1.0f };
    breakToRight = true;
    jinkTimer = 0.0f;
    jinkSide = 1.0f;
    jinkUp = 1.0f;
    flybyActive = false;
    flybyTimer = 0.0f;
}

const char* TitlePilot::StateName(TitlePilotState s)
{
    switch (s)
    {
    case TitlePilotState::Cruise:    return "Cruise";
    case TitlePilotState::Pursue:    return "Pursue";
    case TitlePilotState::Attack:    return "Attack";
    case TitlePilotState::Breakaway: return "Breakaway";
    case TitlePilotState::Evade:     return "Evade";
    case TitlePilotState::Defend:    return "Defend";
    }
    return "?";
}

void TitlePilot::StartFlyby(const XMFLOAT3& point)
{
    flybyActive = true;
    flybyPoint = point;
    flybyTimer = 0.0f;
}

void TitlePilot::ChangeState(TitlePilotState next)
{
    state = next;
    stateTimer = 0.0f;
    burstTimer = 0.0f;
}

// 生きている敵に点数を付け、いちばん高い敵の添字を返す。いなければ-1
int TitlePilot::SelectTarget(const XMFLOAT3& pos, const XMFLOAT3& forward,
                             const std::vector<Enemy>& enemies, int exclude) const
{
    int best = -1;
    float bestScore = -1.0e9f;
    for (int i = 0; i < (int)enemies.size(); i++)
    {
        const Enemy& e = enemies[i];
        if (e.isDestroyed || i == exclude) continue;

        const XMFLOAT3 d = { e.position.x - pos.x, e.position.y - pos.y, e.position.z - pos.z };
        const float dist = sqrtf(Dot(d, d));

        float score = 1.0f - dist / params.distanceScale;   // 近いほど高い
        if (dist > 1.0e-3f)                                  // 正面にいるほど高い。旋回せずに戦える
            score += 0.5f * Dot(forward, { d.x / dist, d.y / dist, d.z / dist });
        if (e.state == EnemyState::Attack) score += params.attackingBonus;  // 撃ち返す絵になる
        if (i == target)                   score += params.keepTargetBonus;

        if (score > bestScore) { bestScore = score; best = i; }
    }
    return best;
}

void TitlePilot::UpdateTarget(float dt, const XMFLOAT3& pos, const XMFLOAT3& forward,
                              const std::vector<Enemy>& enemies, bool canSwitch)
{
    // 今の目標が撃墜されたら、状態に関係なくすぐ外す
    if (target >= (int)enemies.size() || (target >= 0 && enemies[target].isDestroyed))
    {
        target = -1;
        retargetTimer = 0.0f;
    }

    targetTimer += dt;
    retargetTimer -= dt;

    // 攻撃・離脱の最中は目標を替えない。一騎打ちの途中で急に向きが変わってしまう
    if (!canSwitch && target >= 0) return;

    // 長引いた一騎打ちは打ち切る。ほかに敵がいなければ同じ目標のまま続ける
    if (target >= 0 && targetTimer >= params.targetTimeout)
    {
        const int other = SelectTarget(pos, forward, enemies, target);
        targetTimer = 0.0f;
        if (other >= 0)
        {
            target = other;
            retargetTimer = params.retargetInterval;
            return;
        }
    }

    if (target < 0 || retargetTimer <= 0.0f)
    {
        const int next = SelectTarget(pos, forward, enemies, -1);
        if (next != target) targetTimer = 0.0f;
        target = next;
        retargetTimer = params.retargetInterval;
    }
}

// 機首に対して横と少し上へ抜ける方向を決める。離脱中はこの方向を変えない
void TitlePilot::EnterBreakaway(const XMFLOAT3& forward)
{
    const XMFLOAT3 h = Normalized({ forward.x, 0.0f, forward.z }, { 0.0f, 0.0f, 1.0f });
    const XMFLOAT3 right = { h.z, 0.0f, -h.x };   // 水平の右。前(0,0,1)の右が(1,0,0)になる
    const float side = breakToRight ? 1.0f : -1.0f;
    breakDir = Normalized({ h.x + right.x * side * 1.2f, 0.35f, h.z + right.z * side * 1.2f }, h);
    breakToRight = !breakToRight;
    ChangeState(TitlePilotState::Breakaway);
}

// 戦場の中心のまわりを回る。円周上の少し先の点へ向かうので、円から外れていても自然に円へ乗る
XMFLOAT3 TitlePilot::CruiseDirection(const XMFLOAT3& pos) const
{
    const XMFLOAT3& c = params.arenaCenter;
    const float ang = atan2f(pos.x - c.x, pos.z - c.z) + 0.5f;
    const XMFLOAT3 p = { c.x + sinf(ang) * params.cruiseRadius, c.y, c.z + cosf(ang) * params.cruiseRadius };
    return Normalized({ p.x - pos.x, p.y - pos.y, p.z - pos.z }, { 0.0f, 0.0f, 1.0f });
}

// いちばん危ない敵を選ぶ。撃ってくる段階(Attack中のEngage)の敵を最優先し、その中で近い敵
int TitlePilot::SelectThreat(const XMFLOAT3& pos, const std::vector<Enemy>& enemies) const
{
    int best = -1;
    float bestScore = -1.0e9f;
    for (int i = 0; i < (int)enemies.size(); i++)
    {
        const Enemy& e = enemies[i];
        if (e.isDestroyed) continue;
        const XMFLOAT3 d = { e.position.x - pos.x, e.position.y - pos.y, e.position.z - pos.z };
        float score = -sqrtf(Dot(d, d));
        if (e.state == EnemyState::Attack && e.GetAttackPhase() == AttackPhase::Engage) score += 1000.0f;
        if (score > bestScore) { bestScore = score; best = i; }
    }
    return best;
}

// 攻撃者に対して真横へ逃げる(ビーム機動)。敵は偏差で撃つので、横へ動き続け、
// ときどき向きを切り返すと狙いが外れる。上下も一緒に入れ替えて、偏差を縦にも外す。
// ミサイルが迫っているときは、敵機ではなくミサイルに対して真横へ逃げる。
// 真横へ動く相手には比例航法で大きく曲がる必要があり、曲がりきれずに外れやすい
XMFLOAT3 TitlePilot::DefendDirection(float dt, const XMFLOAT3& pos, const XMFLOAT3& vel, const std::vector<Enemy>& enemies,
                                     float missileTti, const XMFLOAT3& missilePos, float& outSpeed)
{
    // ---- 切り返し ----
    jinkTimer -= dt;
    if (jinkTimer <= 0.0f)
    {
        jinkSide = -jinkSide;
        jinkUp = -jinkUp;
        const float r = rand() / (float)RAND_MAX;
        jinkTimer = params.jinkIntervalMin + (params.jinkIntervalMax - params.jinkIntervalMin) * r;
    }

    // ---- カメラのそばを通る(GameSceneが頼んだとき) ----
    // 逃げる方向の代わりに通過点へ向かう。敵は自機を追ってくるので、敵もカメラのそばを通る。
    // ミサイルが迫ったらそちらを優先する(下の通常の回避へ落とす)
    if (flybyActive && missileTti > params.missileBeamTime)
    {
        flybyTimer += dt;
        const XMFLOAT3 to = { flybyPoint.x - pos.x, flybyPoint.y - pos.y, flybyPoint.z - pos.z };
        const float dist = sqrtf(Dot(to, to));
        // 通過点に届いた・通過点が背後へ回った(通り過ぎた)・時間切れ のどれかで終わる
        const bool passed = dist < params.flybyPassDist || Dot(to, vel) < 0.0f;
        if (passed || flybyTimer >= params.flybyTimeout)
        {
            flybyActive = false;
        }
        else
        {
            target = SelectThreat(pos, enemies);   // デバッグ表示用
            outSpeed = params.boostSpeed;
            return Normalized(to, { 0.0f, 0.0f, 1.0f });
        }
    }

    // ---- 何から逃げるか ----
    target = SelectThreat(pos, enemies);
    const bool missileFirst = missileTti <= params.missileBeamTime;
    if (target < 0 && !missileFirst)
    {
        outSpeed = params.cruiseSpeed;
        return CruiseDirection(pos);
    }
    const XMFLOAT3 threatPos = missileFirst ? missilePos : enemies[target].position;

    // 攻撃者から自機への水平方向と、その真横
    const XMFLOAT3 away = { pos.x - threatPos.x, 0.0f, pos.z - threatPos.z };
    const float dist = sqrtf(Dot(away, away));
    const XMFLOAT3 awayDir = Normalized(away, { 0.0f, 0.0f, 1.0f });
    const XMFLOAT3 side = { awayDir.z * jinkSide, 0.0f, -awayDir.x * jinkSide };

    // 離れすぎたら攻撃者の方へ寄せる。敵に見失われるとデモが止まるので、追われ続ける距離を保つ。
    // ミサイルからは寄らない
    float awayWeight = 0.4f;
    if (!missileFirst)
        awayWeight = 0.4f - 1.4f * Saturate((dist - params.keepCloseDist) / 30.0f);

    outSpeed = (missileFirst || dist < params.closeDist) ? params.boostSpeed : params.attackSpeed;
    return Normalized({ side.x + awayDir.x * awayWeight,
                        params.verticalJink * jinkUp,
                        side.z + awayDir.z * awayWeight }, side);
}

// 状態ごとに決めた方向を、最後に安全側へ補正する。
// 視界ではなく「lookAhead秒後にどこにいるか」を先読みし、その位置の高さと戦場からの距離で判断する。
// 危なさを0～1にして混ぜるので、境目で機首がガタつかない
XMFLOAT3 TitlePilot::ApplySafety(XMFLOAT3 dir, const XMFLOAT3& pos, const XMFLOAT3& vel) const
{
    const XMFLOAT3 future = {
        pos.x + vel.x * params.lookAhead,
        pos.y + vel.y * params.lookAhead,
        pos.z + vel.z * params.lookAhead };

    // ---- 戦場からはみ出しそうなら、中心へ向かう水平方向を混ぜる ----
    const float hx = params.arenaCenter.x - future.x;
    const float hz = params.arenaCenter.z - future.z;
    const float d = sqrtf(hx * hx + hz * hz);
    if (d > 1.0e-3f)
    {
        const float t = Saturate((d - params.arenaRadius) / (std::max)(params.arenaMargin, 1.0f));
        dir = Lerp3(dir, { hx / d, 0.0f, hz / d }, t);
    }
    dir = Normalized(dir, { 0.0f, 0.0f, 1.0f });

    // ---- 床・天井。高さを比べるだけで決まる。危ないほど強く上下へ寄せる ----
    const float margin = (std::max)(params.altitudeMargin, 1.0f);
    const float climb = Saturate((params.floorY + margin - future.y) / margin);
    const float dive  = Saturate((future.y - (params.ceilY - margin)) / margin);
    dir.y += ( params.maxClimb - dir.y) * climb;
    dir.y += (-params.maxClimb - dir.y) * dive;

    // ---- 上下の向きに上限をかけ、水平成分を伸縮して長さ1に戻す ----
    dir.y = (std::max)(-params.maxClimb, (std::min)(params.maxClimb, dir.y));
    float h = sqrtf(dir.x * dir.x + dir.z * dir.z);
    if (h < 1.0e-4f)
    {
        // 真上・真下を向いていた。今の進行方向の水平成分を使う
        const float vh = sqrtf(vel.x * vel.x + vel.z * vel.z);
        dir.x = (vh > 1.0e-4f) ? vel.x : 0.0f;
        dir.z = (vh > 1.0e-4f) ? vel.z : 1.0f;
        h = (vh > 1.0e-4f) ? vh : 1.0f;
    }
    const float s = sqrtf(1.0f - dir.y * dir.y) / h;
    dir.x *= s;
    dir.z *= s;
    return dir;
}

TitlePilotOutput TitlePilot::Update(float dt, const XMFLOAT3& pos, const XMFLOAT3& vel, const XMFLOAT3& forward,
                                    const std::vector<Enemy>& enemies, float missileTti, const XMFLOAT3& missilePos)
{
    TitlePilotOutput out;
    stateTimer += dt;
    burstTimer += dt;

    // ---- 脅威の確認。どの状態からでも割り込む ----
    if (state != TitlePilotState::Evade && missileTti <= params.evadeTime)
    {
        stateBeforeEvade = state;
        ChangeState(TitlePilotState::Evade);
        out.startRoll = true;
    }

    if (params.defensiveOnly)
    {
        // 回避だけを続ける。攻撃の状態へは入らない
        if (state != TitlePilotState::Evade && state != TitlePilotState::Defend)
            ChangeState(TitlePilotState::Defend);
    }
    else
    {
        // デバッグUIで防御を切ったとき、Defendのまま残らないようにする
        if (state == TitlePilotState::Defend) ChangeState(TitlePilotState::Cruise);
        flybyActive = false;   // 通過はDefendの間だけ

        // ---- 目標の選択 ----
        const bool canSwitch = (state == TitlePilotState::Cruise || state == TitlePilotState::Pursue);
        UpdateTarget(dt, pos, forward, enemies, canSwitch);

        if (state != TitlePilotState::Evade)
        {
            if (target < 0 && state != TitlePilotState::Cruise)  ChangeState(TitlePilotState::Cruise);
            if (target >= 0 && state == TitlePilotState::Cruise) ChangeState(TitlePilotState::Pursue);
        }
    }

    // ---- 目標との位置関係 ----
    float dist = 0.0f;
    float facing = -1.0f;            // 機首と目標方向の内積。1で真正面
    XMFLOAT3 leadDir = forward;      // 偏差位置への方向
    if (target >= 0 && target < (int)enemies.size())
    {
        const Enemy& e = enemies[target];
        const XMFLOAT3 d = { e.position.x - pos.x, e.position.y - pos.y, e.position.z - pos.z };
        dist = sqrtf(Dot(d, d));
        facing = (dist > 1.0e-3f) ? Dot(forward, { d.x / dist, d.y / dist, d.z / dist }) : 1.0f;

        // 弾が届くまでの時間ぶん、目標の速度で先へずらした位置を狙う
        const float t = dist / (std::max)(params.bulletSpeed, 1.0f);
        const XMFLOAT3 lead = { e.position.x + e.velocity.x * t,
                                e.position.y + e.velocity.y * t,
                                e.position.z + e.velocity.z * t };
        leadDir = Normalized({ lead.x - pos.x, lead.y - pos.y, lead.z - pos.z }, forward);
    }
    const float cosAttack = cosf(params.attackHalfAngle);

    // ---- 状態ごとの行動 ----
    XMFLOAT3 dir = forward;
    switch (state)
    {
    case TitlePilotState::Cruise:
        dir = CruiseDirection(pos);
        out.speed = params.cruiseSpeed;
        break;

    case TitlePilotState::Pursue:
        dir = leadDir;
        out.speed = (dist > params.boostDistance) ? params.boostSpeed : params.attackSpeed;
        if (dist < params.breakawayRange)                           EnterBreakaway(forward);
        else if (dist <= params.attackRange && facing >= cosAttack) ChangeState(TitlePilotState::Attack);
        break;

    case TitlePilotState::Attack:
        dir = leadDir;
        out.speed = params.attackSpeed;
        // 短く区切って撃つ。burstTimerはAttackに入るたびに0から数える
        out.fire = facing >= cosAttack &&
                   fmodf(burstTimer, params.burstOn + params.burstOff) < params.burstOn;
        if (dist < params.breakawayRange)
            EnterBreakaway(forward);
        else if (dist > params.attackRange * 1.2f || facing < cosf(params.attackHalfAngle * 3.0f))
            ChangeState(TitlePilotState::Pursue);   // 目標が射界から外れた
        break;

    case TitlePilotState::Breakaway:
        dir = breakDir;
        out.speed = params.boostSpeed;   // 距離を作るので速く抜ける
        if (dist > params.repositionDist || stateTimer > params.breakawayMaxTime)
            ChangeState(TitlePilotState::Pursue);
        break;

    case TitlePilotState::Evade:
        dir = forward;                   // ロール中はまっすぐ。曲がるとロールが見えにくい
        out.speed = params.attackSpeed;
        if (stateTimer >= params.evadeDuration) ChangeState(stateBeforeEvade);
        break;

    case TitlePilotState::Defend:
        dir = DefendDirection(dt, pos, vel, enemies, missileTti, missilePos, out.speed);
        break;
    }

    // ---- 最後に安全確認で補正する。どの状態でも必ず効く ----
    out.desiredDir = ApplySafety(dir, pos, vel);
    return out;
}
