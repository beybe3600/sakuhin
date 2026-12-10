#pragma once
#include <DirectXMath.h>
#include <vector>
#include <algorithm>
#include "Bullet.h"
#include "MissileTypes.h"
#include "ExhaustState.h"
using namespace DirectX;

enum class EnemyState
{
    Patrol,
    Attack,  // 自機を捕捉し、攻撃パスを繰り返す
    Search   // 見失った直後。最後に見た位置へしばらく食らいつく
};

// 1回の攻撃パスは Engage(複数回撃つ) -> Breakaway(離脱) の2フェーズで1周する。
// 張り付いたまま撃ち続けさせないための区切りであり、
// Breakaway 中に敵が自機の側方～前方へ抜けることで自機側の反撃の窓が生まれる。
enum class AttackPhase
{
    Engage,
    Breakaway
};

// 敵の武器。併用型は遠くからミサイルを撃ち、近づいたら機銃に切り替える
enum class EnemyWeapon
{
    Gun,
    GunAndMissile
};

class Enemy
{
public:
    XMFLOAT3 position = { 0.0f, 0.0f, 0.0f };

    // ミサイルの比例航法が目標の速度を要るので公開する。
    // 移動は巡回・戦闘・捜索すべてFlyToward()を通るので、そこで更新している
    XMFLOAT3 velocity = { 0.0f, 0.0f, 0.0f };
    XMVECTOR rotation = XMQuaternionIdentity();
    XMFLOAT3 patrolStart = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 patrolEnd = { 0.0f, 0.0f, 0.0f };
    float speed = 14.0f;
    bool isDestroyed = false;
    // 撃墜エフェクトを出したか。isDestroyedは撃墜後ずっと真なので、
    // これと組み合わせて「撃墜された瞬間」の1回だけを取り出す
    bool explosionSpawned = false;
    XMFLOAT3 halfExtent = { 3.4f, 1.0f, 2.7f };
    int hp = 10;

    // 噴射炎の今の状態。値を持つだけで、強さはGameSceneが決め、描画もGameSceneが行う
    // (Enemy自身は炎の描き方を知らない)
    ExhaustState exhaust;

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

    // ===== 高度制限 =====
    // 追尾させると巡回エリアの外へ出るため、自機と同様の天井/床が要る
    float minAltitude = -80.0f;
    float maxAltitude = 85.0f;

    // ===== 僚機との間隔 =====
    // 全員が同じ自機を狙うと同じ点へ集まるので、近い僚機から離れる向きを進路に混ぜる。
    // 旋回の慣性を通すので、急に割り込まれたときの保険としてminSeparationで位置も押し戻す
    float separationRadius = 30.0f;  // この距離より近い僚機から離れようとする
    float separationWeight = 1.5f;   // 目標方向に対する離れる向きの強さ
    float minSeparation    = 8.0f;   // これより近づいたら位置を直接押し戻す(機体約2機分)

    // GameSceneが毎フレーム書き込む。近い僚機から離れる向き(近いほど長い)
    XMFLOAT3 separation = { 0.0f, 0.0f, 0.0f };

    // ===== 索敵 =====
    EnemyState state = EnemyState::Patrol;
    float sightRadius = 100.0f;      // 未捕捉時の索敵距離
    float loseSightRadius = 120.0f; // 捕捉後はここまで粘る
    float sightHalfAngle = 1.2217f; // 約70度
    float memoryDuration = 6.0f;    // 見失ってから追い続ける秒数(Search)

    // ===== 戦闘機動 =====
    // 速度・旋回とも自機(ブースト90 / 旋回1.6)より必ず低く保つこと。
    // ここを上回ると「振り切れない・追いつけない」不利な張り付きが起きる。
    float combatSpeed = 90.0f;      // 追尾中の速度。自機の巡航(60)より速く、ブースト(90)以下
    float combatTurnRate = 1.35f;   // 追尾中の旋回レート上限(rad/s)

    int   shotsPerPass = 6;         // 1回の攻撃パスで撃つ弾数。撃ち切ったら離脱する
    float engageTimeout = 6.0f;     // 撃ち切れなくてもこの秒数で離脱へ移る
    float breakawayRange = 14.0f;   // これより近づいたら撃ち切る前でも離脱
    float breakawayDuration = 1.0f; // 最低限この秒数は離脱を続ける
    float breakawaySpeedMul = 1.4f; // 離脱中だけ加速して距離を作る
    float repositionDist = 35.0f;   // ここまで離れたら再突入
    float repositionTimeout = 2.5f; // 離れられなくても最終的に再突入させる保険

    float fireRange = 75.0f;
    float fireHalfAngle = 0.2618f;  // 約15度。機首が捉えているときだけ撃つ
    float leadFactor = 1.0f;        // 偏差射撃の強さ。0で直射

    // ===== 攻撃用の弾 =====
    std::vector<Bullet> bullets;
    float fireCooldown = 0.0f;
    float fireInterval = 0.35f;   // 1パス内の連射間隔
    float bulletSpeed = 200.0f;   // 敵自身の離脱速度(combatSpeed*breakawaySpeedMul=126)を大きく上回ること
    float bulletLifeTime = 4.0f;
    int bulletDamage = 1;

    // ===== ミサイル(weapon == GunAndMissile のとき) =====
    // 機銃とは別に数え、射程も分ける。1パスにmissilesPerPass発まで、missileFireRange内で機首が向いたら撃つ
    EnemyWeapon weapon = EnemyWeapon::Gun;
    std::vector<Missile> missiles;
    bool  missileFiredThisFrame = false;   // UpdateAIの頭で下ろし、撃ったら立てる。発射音の合図用(Enemy自身は音を知らない)
    float missileCooldown = 0.0f;
    float missileInterval = 3.0f;          // 発射間隔
    int   missileMaxInFlight = 1;          // 飛翔中の上限。重なって回避が成立しなくなるのを防ぐ
    float missileSpeed = 110.0f;           // 自機のブースト(90)をわずかに上回る。振り切れないのでロールで避ける
    float missileLifeTime = 8.0f;
    int   missileDamage = 3;
    float missileNavConstant = 3.0f;
    float missileMaxLateralAccel = 120.0f; // 自機のミサイル(260)より鈍く、曲がりきれず外れうる
    float missileProximityFuse = 3.0f;
    float missileFireHalfAngle = 0.5236f;  // 30度。誘導で曲がるので、機銃より広く構える
    // 機銃の射程(fireRange)より遠くから撃たせ、近づく前に1発撃っておく形にする
    float missileFireRange = 120.0f;
    int   missilesPerPass  = 1;

    void UpdatePatrolOnly(float dt);   // 巡回だけ。索敵も射撃もしない(タイトル・決着後用)
    void UpdateAI(float dt, const XMFLOAT3& playerPos, const XMFLOAT3& playerVel);

    // タイトルの戦闘デモ用。視界に関係なく自機を追わせる。
    // 巡回中なら交戦に入り、見失って捜索しているときも今の自機の位置へ向かわせる
    void EngagePlayer(const XMFLOAT3& playerPos);
    // 交戦をやめて巡回へ戻す。タイトルからゲームへ移るとき、デモの攻撃を持ち越さないために使う
    void Disengage();
    bool CheckHit(const XMFLOAT3& bulletPos, float bulletRadius) const;
    // 線分p0→p1が機体の箱(radiusぶん膨らませる)を通ったか。
    // 当たったら箱に入った点の割合をoutTに入れる(0=p0, 1=p1)
    bool IntersectSegment(const XMFLOAT3& p0, const XMFLOAT3& p1, float radius, float& outT) const;

    // デバッグ表示用
    AttackPhase GetAttackPhase() const { return attackPhase; }
    int GetShotsFiredThisPass() const { return shotsFiredThisPass; }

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

    // ===== 戦闘の内部状態 =====
    AttackPhase attackPhase = AttackPhase::Engage;
    int   shotsFiredThisPass = 0;
    int   missilesFiredThisPass = 0;   // ミサイルは機銃の弾数とは別に数える
    float engageTimer = 0.0f;
    float breakawayTimer = 0.0f;
    XMFLOAT3 lastKnownPlayerPos = { 0.0f, 0.0f, 0.0f };
    float searchTimer = 0.0f;

    // 巡回・戦闘・捜索で共通の飛行モデル。
    // 目標点へ旋回レート上限つきで機首を向け、その向きへ前進する。
    // 状態ごとに別実装にすると遷移時に姿勢が飛ぶので必ずここを通す。
    void FlyToward(float dt, const XMFLOAT3& target, float turnRate, float moveSpeed);
    void UpdateBank(float dt, float targetBank);
    void PickNewWaypoint();
    void UpdatePatrol(float dt);
    void UpdateCombat(float dt, const XMFLOAT3& playerPos, const XMFLOAT3& playerVel);
    void UpdateSearch(float dt);
    void UpdateBullets(float dt);
    void UpdateMissiles(float dt, const XMFLOAT3& playerPos, const XMFLOAT3& playerVel);
    void TryFireMissile(const XMFLOAT3& aimPoint, float distToPlayer);
    void EnterAttack();
    void EnterPatrol();
    XMFLOAT3 PredictPlayerPos(const XMFLOAT3& playerPos, const XMFLOAT3& playerVel, float dist) const;
    void TryFire(const XMFLOAT3& aimPoint, float distToPlayer);
};
