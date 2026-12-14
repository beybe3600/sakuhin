#pragma once
#include <DirectXMath.h>
#include <cmath>
using namespace DirectX;

// 自機を操縦する入力。Planeはキーボードを直接読まず、これを受け取る。
// コントローラーに対応するときは、GameScene側でこれを作る部分だけを差し替える
struct PlaneInput
{
    bool forward   = false;   // W
    bool boost     = false;   // Shift
    bool bankLeft  = false;   // A
    bool bankRight = false;   // D
    bool roll      = false;   // Space。押している間true。押した瞬間はPlaneが見分ける
};

class Plane
{
public:
    bool isBoosting = false;
    int hp = 5;
    int maxHp = 5;
    float hitRadius = 1.0f;

    // マウスの相対移動量(Raw Inputのカウント)。mouseSensitivityを掛けてAddAimInputへ渡す
    void OnMouseDelta(int dx, int dy);
    // 機首の目標を回す入口(rad)。入力の種類に依存しない。
    // コントローラーではスティック量 × 旋回速度 × dt をここへ渡せば、マウスと同じ制限(溜め・角速度)がかかる
    void AddAimInput(float dYaw, float dPitch);
    void Update(float dt, const PlaneInput& input);

    // クリア後・開始演出の直進(UpdateFlyOff)で最終的に向く水平方向。
    // 見た目の姿勢は目標の向きより遅れているので、GetRotationから取ると曲がり切る前の向きになる
    XMFLOAT3 GetFlyOffHeading() const { return { sinf(yaw), 0.0f, cosf(yaw) }; }

    // タイトル用の自動操縦。キーボードを一切読まないので、
    // タイトル中にShift/Space/WASDを押しても反応しない。
    // scaleは0.0～1.0。速度と旋回をまとめて弱める(0で停止)。
    void UpdateAutoPilot(float dt, float scale = 1.0f);

    // 撃墜後の落下。操縦は効かず、重力で落ちながら機軸まわりにきりもみする。
    // cameraRotationは撃墜された瞬間の値のまま動かさない(回すと画面ごと回ってしまう)。
    // 高度制限もかけないので、海面に届いたかどうかはGameSceneが判定する。
    void UpdateFalling(float dt);

    // クリア後の飛び立ち。操縦は効かず、旋回をやめて今向いている方向へspeed(m/s)でまっすぐ進む。
    // 機首は水平へ、傾きは0へなめらかに戻す。ここで姿勢を作り直すので、
    // 撃墜時に急降下していても海へ突っ込まずに水平飛行へ移る。
    // ゲーム開始の演出(GameScene::UpdateStartIntro)でも、走り込みの直進に使う。
    void UpdateFlyOff(float dt, float speed);

    // タイトルの戦闘デモ用。TitlePilotが決めた方向へ機首を向けて前進する。キー入力は読まない。
    // yaw/pitchを書き換えてからUpdateOrientationを通すので、溜め・角速度の上限はプレイ中と同じにかかり、
    // 開始演出へ移ったときも姿勢がつながる
    void UpdateTitleCombat(float dt, const XMFLOAT3& desiredDir, float speed, bool startRoll);

    // バレルロールを始める。ロール中・クールダウン中なら何もせずfalse。
    // プレイ中はUpdateBarrelRollがSpaceを押した瞬間に、タイトルではUpdateTitleCombatが呼ぶ
    bool TryStartRoll();
    bool IsBoosting() const { return isBoosting; }
    // ブーストの加速の進み具合。0=巡航, 1=最高速
    float GetBoostSpeed01() const { return boostSpeed01; }
    // ブーストを押していて、最高速に届いている
    bool IsAtTopSpeed() const { return isBoosting && boostSpeed01 >= 1.0f; }
    bool  IsRolling() const { return isRolling; }
    float GetRollCooldownRemaining() const { return rollCooldownTimer; }
    void  ResetRollCooldown() { rollCooldownTimer = 0.0f; }
    XMFLOAT3 GetPosition() const { return position; }
    XMVECTOR GetRotation() const { return currentRotation; }
    XMVECTOR GetCameraRotation() const { return cameraRotation; }
    XMVECTOR GetAimDirection() const;
    XMFLOAT3 GetVelocity() const { return velocity; }
    float GetBoostBlurIntensity() const { return boostBlurIntensity; }
    float GetSpeedLineTime() const { return speedLineTime; }

    void TakeDamage(int amount)
    {
        hp -= amount;
        if (hp < 0) hp = 0;
    }
    bool IsDead() const { return hp <= 0; }
    int GetHP() const { return hp; }

    // 現在の実速度。ImGuiで数値を詰めるときの確認用
    float GetCurrentSpeed() const
    {
        return sqrtf(velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z);
    }

    // ===== 調整パラメータ =====
    // 飛び心地は実際に飛ばさないと決まらないので、ImGuiから直接触れるようpublicに置く。
    // 敵の combatSpeed / combatTurnRate はここの値を基準に決めているので、
    // 速度や旋回を変えたら Enemy 側も合わせて見直すこと。

    // ---- 移動 ----
    float baseSpeed = 60.0f;        // W押しっぱなしの巡航速度
    float idleSpeed = 50.0f;        // 未操作時に勝手に進む速度。W押下でbaseSpeedに切り替わる
    float boostMultiplier = 1.5f;   // Shift時の倍率。baseSpeedと合わせてブースト時 90.0
    float boostAccelTime = 1.0f;    // Shiftを押してから最高速に届くまで(秒)
    float boostDecelTime = 0.8f;    // Shiftを離してから巡航速度に戻るまで(秒)
    float turnSmoothSpeed = 3.5f;   // 目標姿勢へ追従する速さ

    // ---- 視点移動の制限 ----
    float mouseSensitivity = 0.009f; // マウス1カウントあたりの回転(rad)。Raw InputにはOSの加速がかからない
    float maxTurnRate = 1.6f;    // 旋回速度の上限(rad/s) ≒ 92度/秒
    float maxLookAhead = 0.6f;   // 入力を溜め込める量(rad) ≒ 34度

    // ---- バンク(左右の傾き) ----
    float tiltMax = XM_PI / 6.0f; // 最大傾き(30度)
    float tiltSmooth = 6.0f;      // 傾きの補間速度
    // バンク角に応じて機首を回り込ませる。旋回角速度 = bankTurnRate * sin(バンク角)。
    // sinで頭打ちになるので暴れない。tiltMaxを上げると旋回の効きも強くなる。
    float bankTurnRate = 1.6f;    // 最大バンク時の旋回角速度の係数(rad/s)

    // ---- バレルロール ----
    float rollDuration = 0.6f;
    float rollCooldown = 1.5f;   // ロールを始めてから、次に出せるまで(世界時間)

    // ---- 高度制限 ----
    float minAltitude = -120.0f; // 安全用の下限。海面(-100)より下に置き、墜落の判定はGameSceneが行う
    float maxAltitude = 90.0f;      // ここから上は危険空域。入れるがHPが減る(判定はGameScene)
    float hardMaxAltitude = 150.0f; // 念のための天井。雲の上面(130)より上に置く

    // ---- タイトル用の自動操縦 ----
    float autoPilotSpeed = 50.0f;    // タイトル中の飛行速度。プレイ中の未操作時(idleSpeed)に合わせる
    float autoPilotYawRate = 0.5f;   // 旋回の角速度(rad/s)
                                     // 旋回半径 = speed / yawRate ≒ 100。敵の巡回半径(90)と同じくらいにする

    // ---- タイトルの戦闘デモ ----
    float titleBankFullAngle = 0.5f;  // 曲がりたい角度(rad)がこれ以上で最大バンク
    float titleSpeedSmooth   = 2.0f;  // 速度の切り替え(巡航/攻撃/ブースト)の滑らかさ

    // ---- 撃墜後の落下 ----
    float fallGravity       = 25.0f;  // 落下の加速度
    float fallDrag          = 0.4f;   // 水平方向の減速(1秒あたり)
    float fallSpinSpeed     = 4.0f;   // きりもみの角速度(rad/s)
    float fallNoseDownSpeed = 1.5f;   // 機首を進行方向へ向ける速さ(rad/s)

private:
    void UpdateBarrelRoll(float dt, bool rollHeld);
    void AdvanceBarrelRoll(float dt);   // ロール中の回転角を進める。入力は読まない
    void UpdateBank(float dt, bool bankLeft, bool bankRight);
    void ApplyBankTurn(float dt);
    void UpdateOrientation(float dt);
    void UpdateMovement(float dt, bool forward, bool boost);

private:
    XMFLOAT3 position = { 0.0f, 0.0f, 0.0f };

    // マウス操作による機首の向き
    float yaw = 0.0f;
    float pitch = 0.0f;
    float rollDirection = 1.0f;
    XMVECTOR steeringRotation = XMQuaternionIdentity();

    float tiltRoll = 0.0f;        // 左右移動による現在の傾き

    // 左入力に対するバンクの向き。+1.0fで「左入力 → 左へ倒れて左へ回る」。
    // 見た目と旋回方向をまとめて反転したいときは、ここだけを -1.0f にする。
    // A/D入力・バレルロールの向き判定・旋回の符号がすべてこの1箇所を見る。
    static constexpr float bankSign = 1.0f;

    XMFLOAT3 velocity = { 0.0f, 0.0f, 0.0f };

    // 実際に描画・移動に使う、Slerp補間済みの姿勢
    XMVECTOR currentRotation = XMQuaternionIdentity();
    XMVECTOR cameraRotation = XMQuaternionIdentity();
    // バレルロール
    bool isRolling = false;
    float rollTimer = 0.0f;
    float rollAngle = 0.0f;
    bool prevSpaceDown = false;   // 前フレームのPlaneInput::roll。押した瞬間を見分ける
    float rollCooldownTimer = 0.0f;

    float boostBlurIntensity = 0.0f;
    float boostSpeed01 = 0.0f;   // ブーストの加速の進み具合。UpdateMovementが増減させる
    float speedLineTime = 0.0f;

    // 実際に機体へ適用されている角度。yaw/pitchはマウスが積み上げた目標値で、
    // こちらが上限をかけながらそこへ追いついていく。
    float appliedYaw = 0.0f;
    float appliedPitch = 0.0f;

    // タイトルの戦闘デモでの実際の速度。目標の速度へ滑らかに寄せる
    float titleSpeed = 50.0f;
};