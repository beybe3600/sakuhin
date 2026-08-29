#pragma once
#include <DirectXMath.h>
#include <vector>
#include <algorithm>
#include "Bullet.h"
using namespace DirectX;

enum class EnemyState
{
    Patrol,
    Attack
};

class Enemy
{
public:
    XMFLOAT3 position = { 0.0f, 0.0f, 0.0f };
    XMVECTOR rotation = XMQuaternionIdentity();
    XMFLOAT3 patrolStart = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 patrolEnd = { 0.0f, 0.0f, 0.0f };
    float speed = 14.0f;
    bool isDestroyed = false;
    XMFLOAT3 halfExtent = { 3.4f, 1.0f, 2.7f };
    int hp = 10;
    int maxHp = 100;

    // ===== 巡回エリア設定 =====
    XMFLOAT3 patrolCenter = { 0.0f, 10.0f, 80.0f }; // 巡回の中心点
    float patrolRadiusXZ = 80.0f;  // 水平方向の巡回半径
    float patrolRadiusY = 20.0f;   // 上下方向の巡回幅
    float waypointReachDist = 10.0f; // このくらい近づいたら次の目標を選び直す
                                     // 慣性でピンポイントに到達できないため広めにとる

    // ===== 旋回の慣性 =====
    float patrolTurnRate = 0.9f;     // 旋回速度の上限(rad/s)。小さいほど大回りになる
    float maxBankAngle = XM_PIDIV4;  // 旋回中の最大バンク角(45度)
    float bankPerRadian = 1.1f;      // 進路のズレ1radあたりどれだけ傾けるか
    float bankSmooth = 3.0f;         // バンクの追従速度
    float waypointTimeout = 12.0f;   // 回り込めないまま経過したら目標を選び直す秒数

    // ===== 索敵・攻撃AI =====
    EnemyState state = EnemyState::Patrol;
    float sightRadius = 40.0f;
    float loseSightRadius = 55.0f;
    float sightHalfAngle = XM_PIDIV4;
    float turnSpeed = 3.0f;

    // ===== 攻撃用の弾 =====
    std::vector<Bullet> bullets;
    float fireCooldown = 0.0f;
    float fireInterval = 1.2f;
    float bulletSpeed = 25.0f;
    float bulletLifeTime = 4.0f;
    int bulletDamage = 1;

    void Update(float dt);
    void UpdateAI(float dt, const XMFLOAT3& playerPos);
    bool CheckHit(const XMFLOAT3& bulletPos, float bulletRadius) const;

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
    XMFLOAT3 currentWaypoint = { 0.0f, 0.0f, 0.0f };
    bool waypointInitialized = false;

    // バンク(傾き)を含まない、進行方向そのものの姿勢。
    // これを目標へ遅れて追従させ、移動はこの向きに沿って行うことで進路が弧を描く。
    XMVECTOR headingRotation = XMQuaternionIdentity();
    float currentBank = 0.0f;
    float waypointTimer = 0.0f;
    bool  headingInitialized = false;

    void UpdateBank(float dt, float targetBank);
    void PickNewWaypoint();
    void UpdatePatrol(float dt);
    void UpdateAttack(float dt, const XMFLOAT3& playerPos);
    void UpdateBullets(float dt);
};