#pragma once
#include <DirectXMath.h>
#include <Windows.h>
#include "Particle.h"
#include <vector>
using namespace DirectX;

class Plane
{
public:
    bool isBoosting = false;
    int hp = 5;
    int maxHp = 5;
    float hitRadius = 1.0f;

    void OnMouseMove(int x, int y);
    void Update(float dt);

    // タイトル用の自動操縦。キーボードを一切読まないので、
    // タイトル中にShift/Space/WASDを押しても反応しない。
    // scaleは0.0～1.0。Transition中に0へ落として滑らかに停止させる。
    void UpdateAutoPilot(float dt, float scale = 1.0f);
    bool IsBoosting() const { return isBoosting; }
    XMFLOAT3 GetPosition() const { return position; }
    XMVECTOR GetRotation() const { return currentRotation; }
    XMVECTOR GetCameraRotation() const { return cameraRotation; }
    XMVECTOR GetAimDirection() const;
    XMFLOAT3 GetVelocity() const { return velocity; }
    float GetSpeedLineIntensity() const { return speedLineIntensity; }
    float GetSpeedLineTime() const { return speedLineTime; }

    void TakeDamage(int amount)
    {
        hp -= amount;
        if (hp < 0) hp = 0;
    }
    bool IsDead() const { return hp <= 0; }
    int GetHP() const { return hp; }
private:
    void UpdateBarrelRoll(float dt);
    void UpdateBank(float dt);
    void ApplyBankTurn(float dt);
    void UpdateOrientation(float dt);
    void UpdateMovement(float dt);

private:
    XMFLOAT3 position = { 0.0f, 0.0f, 0.0f };

    // マウス操作による機首の向き（旧Cameraから移動）
    float yaw = 0.0f;
    float pitch = 0.0f;
    int lastMouseX = 0;
    int lastMouseY = 0;
    bool firstMouse = true;
    float rollDirection = 1.0f;
    XMVECTOR steeringRotation = XMQuaternionIdentity();
    const float XM_PIDIV6 = XM_PI / 6.0f;
    std::vector<SmokeParticle> smokeParticles;
    float smokeSpawnTimer = 0.0f;
    const float smokeSpawnInterval = 0.03f;
    // 高度制限
    const float minAltitude = -90.0f; // 海に潜らない下限
    const float maxAltitude = 90.0f; // 空を突き抜けない上限
    const std::vector<SmokeParticle>& GetSmokeParticles() const { return smokeParticles; }

    float tiltRoll = 0.0f;        // 左右移動による傾き
    float tiltMax = XM_PIDIV6;    // 最大傾き（30度）
    float tiltSmooth = 6.0f;      // 傾きの補間速度

    // ---- 協調旋回 ----
    // バンク角に応じて機首を回り込ませる。旋回角速度 = bankTurnRate * sin(バンク角)。
    // sinで頭打ちになるので暴走しない。tiltMaxを上げると旋回の効きも強くなる。
    float bankTurnRate = 1.6f;   // 最大バンク時の旋回角速度の係数(rad/s)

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
    float rollDuration = 0.6f;
    float rollAngle = 0.0f;
    bool prevSpaceDown = false;

    float speedLineIntensity = 0.0f;
    float speedLineTime = 0.0f;

    // 移動パラメータ
    float baseSpeed = 5.0f;
    float boostMultiplier = 4.5f;
    float turnSmoothSpeed = 3.5f;

    // 視点移動の制限
    float maxTurnRate = 1.6f;    // 旋回速度の上限(rad/s) ≒ 92度/秒
    float maxLookAhead = 0.6f;   // 入力を溜め込める上限(rad) ≒ 34度

    // 実際に機体へ適用されている角度。yaw/pitchはマウスが積み上げた目標値で、
    // こちらが上限をかけながらそこへ追いついていく。
    float appliedYaw = 0.0f;
    float appliedPitch = 0.0f;

    // タイトル用の自動操縦パラメータ
    float autoPilotSpeed = 8.0f;     // タイトル中の飛行速度
    float autoPilotYawRate = 0.35f;  // 旋回の角速度(rad/s)
                                     // 旋回半径 = speed / yawRate ≒ 23
};