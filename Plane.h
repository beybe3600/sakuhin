#pragma once
#include <DirectXMath.h>
#include <Windows.h>
using namespace DirectX;

class Plane
{
public:
    bool isBoosting = false;
    void OnMouseMove(int x, int y);
    void Update(float dt);
    bool IsBoosting() const { return isBoosting; }
    XMFLOAT3 GetPosition() const { return position; }
    XMVECTOR GetRotation() const { return currentRotation; }
    XMVECTOR GetCameraRotation() const { return cameraRotation; }
    XMVECTOR GetAimDirection() const;
    XMFLOAT3 GetVelocity() const { return velocity; }
private:
    void UpdateBarrelRoll(float dt);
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

    float tiltRoll = 0.0f;        // 左右移動による傾き
    float tiltMax = XM_PIDIV6;    // 最大傾き（30度）
    float tiltSmooth = 6.0f;      // 傾きの補間速度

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

    

    // 移動パラメータ
    float baseSpeed = 5.0f;
    float boostMultiplier = 4.5f;
    float turnSmoothSpeed = 3.5f;
};