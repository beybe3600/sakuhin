#pragma once
#include <DirectXMath.h>
#include <vector>
#include "Enemy.h"
using namespace DirectX;

// タイトルの戦闘デモで自機を操る「考える役」。
// 自機と敵の状態から、向かう方向・速度・射撃・ロールを決めるだけで、機体そのものは動かさない
// (動かすのはPlane::UpdateTitleCombat)。
// 敵の位置はすべて分かっている前提で動き、探索はしない。見失ってうろつく時間はデモでは退屈になるため
struct TitlePilotParams
{
    // ---- 目標の選択 ----
    float retargetInterval = 1.0f;   // 目標を選び直す間隔(秒)
    float targetTimeout    = 15.0f;  // 同じ目標をこれだけ追っても落とせなければ、ほかの敵へ替える
    float distanceScale    = 150.0f; // 距離の点数がこの距離で0になる
    float keepTargetBonus  = 0.3f;   // 今の目標への加点。目標がコロコロ変わるのを防ぐ
    float attackingBonus   = 0.3f;   // 自分を狙っている敵(state == Attack)への加点

    // ---- 追尾・攻撃 ----
    float boostDistance   = 120.0f;  // これより遠ければブーストで詰める
    float attackRange     = 80.0f;   // この距離以内で機首が向いていれば攻撃
    float attackHalfAngle = 0.17f;   // 約10度。機首がこの角度以内なら撃つ
    float burstOn         = 0.5f;    // 連射する時間(秒)
    float burstOff        = 0.5f;    // 撃ち止める時間(秒)。撃ちっぱなしだとすぐ落としてしまう
    float bulletSpeed     = 220.0f;  // 偏差の計算用。GameSceneが毎フレームWeapon::bulletSpeedで上書きする

    // ---- 離脱 ----
    float breakawayRange   = 20.0f;  // これより近づいたら横へ抜ける
    float repositionDist   = 60.0f;  // ここまで離れたら再び追う
    float breakawayMaxTime = 4.0f;   // 離れられなくても、この秒数で追尾へ戻す

    // ---- 回避 ----
    float evadeTime     = 0.4f;      // 敵ミサイルの着弾までこれ以下(秒)でロール
    float evadeDuration = 0.6f;      // 回避を続ける時間。Plane::rollDurationと同じくらい

    // ---- 速度 ----
    // GameSceneがPlaneの値で毎フレーム上書きする。ここの初期値は上書き前の仮の値
    float cruiseSpeed = 50.0f;       // 巡航。Plane::idleSpeed(プレイ中の未操作時)
    float attackSpeed = 60.0f;       // 追尾・攻撃。Plane::baseSpeed(W押しっぱなし)
    float boostSpeed  = 90.0f;       // 遠い目標へ詰めるとき・離脱。baseSpeed * boostMultiplier

    // ---- 戦場 ----
    XMFLOAT3 arenaCenter = { 5.0f, 10.0f, 75.0f }; // GameScene::Initで敵の巡回中心の平均を入れる
    float arenaRadius  = 220.0f;     // 先読み位置がこれより外へ出たら中心へ戻す。タイトルカメラの軌道(110)より広くする
    float arenaMargin  = 50.0f;      // 戻す力が最大になるまでのはみ出し量
    float cruiseRadius = 140.0f;     // 目標がいないときに回る円の半径

    // ---- 安全確認 ----
    float lookAhead      = 2.0f;     // 何秒先の位置で判定するか。距離でなく秒なので速度が変わっても同じ感覚になる
    float floorY         = -30.0f;   // これより下へは行かない。岩のてっぺん(-40)より上なので岩の判定が要らない
    float ceilY          = 70.0f;    // これより上へは行かない。危険空域(Plane::maxAltitude=90)より下に置く
    float altitudeMargin = 30.0f;    // 床・天井のこの手前から補正を始める
    float maxClimb       = 0.6f;     // 向かう方向のyの上限(上下とも)。真上・真下へ向かう不自然な動きを防ぐ

    // ---- 防御(敵の攻撃をかわし続ける) ----
    bool  defensiveOnly   = true;    // trueなら攻撃せず、回避だけを続ける
    float jinkIntervalMin = 1.2f;    // 左右の切り返しの間隔(秒)。この範囲でランダムに決める
    float jinkIntervalMax = 2.4f;
    float verticalJink    = 0.25f;   // 切り返しのたびに上下も入れ替える量。弾の偏差を上下にも外す
    float keepCloseDist   = 90.0f;   // 攻撃者がこれより離れたら寄っていく。敵が見失う距離(120)より内側に置く
    float closeDist       = 40.0f;   // 攻撃者がこれより近ければブーストで振り切る
    float missileBeamTime = 2.5f;    // 敵ミサイルの着弾までこれ以下なら、敵機ではなくミサイルに対して真横へ逃げる

    // ---- カメラのそばを通る ----
    float flybyTimeout  = 8.0f;      // 通過点へ向かってもこの秒数で諦める
    float flybyPassDist = 6.0f;      // 通過点にこれだけ近づいたら通過とみなす
};

enum class TitlePilotState
{
    Cruise,     // 目標がいない。戦場の中心のまわりを回る
    Pursue,     // 目標の偏差位置へ向かう
    Attack,     // 機首が目標を捉えている。短く区切って撃つ
    Breakaway,  // 近づきすぎたので横へ抜ける
    Evade,      // 敵ミサイルが迫ったのでロールする。終わったら元の状態へ戻る
    Defend      // 攻撃はせず、いちばん危ない敵に対して真横へ逃げ、切り返しを続ける
};

struct TitlePilotOutput
{
    XMFLOAT3 desiredDir = { 0.0f, 0.0f, 1.0f }; // 向かいたい方向(正規化済み)
    float speed     = 50.0f;
    bool  fire      = false;   // 機銃
    bool  startRoll = false;   // ロールを始める
};

class TitlePilot
{
public:
    TitlePilotParams params;

    void Reset();

    // forwardは機首の向き(Plane::GetAimDirection)。
    // missileTti・missilePosは最も近い敵ミサイルの着弾までの時間と位置(GameScene::FindMissileThreat。無ければ巨大値)
    TitlePilotOutput Update(float dt, const XMFLOAT3& pos, const XMFLOAT3& vel, const XMFLOAT3& forward,
                            const std::vector<Enemy>& enemies, float missileTti, const XMFLOAT3& missilePos);

    // デバッグ表示用
    TitlePilotState GetState() const { return state; }
    int GetTargetIndex() const { return target; }
    static const char* StateName(TitlePilotState s);

    // 通過点を通らせる。GameSceneがタイトルカメラのそばの点を渡す。
    // Defendの間だけ効き、通り過ぎるか時間切れで自動的に終わる
    void StartFlyby(const XMFLOAT3& point);
    bool IsFlybyActive() const { return flybyActive; }

private:
    int  SelectTarget(const XMFLOAT3& pos, const XMFLOAT3& forward,
                      const std::vector<Enemy>& enemies, int exclude) const;
    void UpdateTarget(float dt, const XMFLOAT3& pos, const XMFLOAT3& forward,
                      const std::vector<Enemy>& enemies, bool canSwitch);
    void ChangeState(TitlePilotState next);
    void EnterBreakaway(const XMFLOAT3& forward);
    XMFLOAT3 CruiseDirection(const XMFLOAT3& pos) const;
    XMFLOAT3 ApplySafety(XMFLOAT3 dir, const XMFLOAT3& pos, const XMFLOAT3& vel) const;
    int  SelectThreat(const XMFLOAT3& pos, const std::vector<Enemy>& enemies) const;
    XMFLOAT3 DefendDirection(float dt, const XMFLOAT3& pos, const XMFLOAT3& vel, const std::vector<Enemy>& enemies,
                             float missileTti, const XMFLOAT3& missilePos, float& outSpeed);

    TitlePilotState state = TitlePilotState::Cruise;
    TitlePilotState stateBeforeEvade = TitlePilotState::Cruise;
    float stateTimer    = 0.0f;
    int   target        = -1;      // enemiesの添字。-1は目標なし
    float targetTimer   = 0.0f;    // 今の目標を追い始めてからの時間
    float retargetTimer = 0.0f;
    float burstTimer    = 0.0f;
    XMFLOAT3 breakDir   = { 0.0f, 0.0f, 1.0f };  // 離脱に入った瞬間に決めた、抜ける方向(ワールド)
    bool  breakToRight  = true;    // 離脱のたびに左右を入れ替え、同じ側にばかり抜けないようにする
    float jinkTimer     = 0.0f;    // 次の切り返しまでの時間
    float jinkSide      = 1.0f;    // +1で攻撃者から見て右、-1で左へ逃げる
    float jinkUp        = 1.0f;    // +1で少し上、-1で少し下へ逃げる
    bool  flybyActive   = false;   // カメラのそばの通過点へ向かっている最中
    XMFLOAT3 flybyPoint = { 0.0f, 0.0f, 0.0f };
    float flybyTimer    = 0.0f;
};
