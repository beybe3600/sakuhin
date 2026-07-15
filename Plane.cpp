#include "Plane.h"
#include <xpolymorphic_allocator.h>

void Plane::OnMouseMove(int x, int y)
{
    if (firstMouse)
    {
        lastMouseX = x;
        lastMouseY = y;
        firstMouse = false;
        return;
    }
    
    float dx = (x - lastMouseX) * 0.009f;
    float dy = (y - lastMouseY) * 0.009f;
    lastMouseX = x;
    lastMouseY = y;

    yaw += dx;
    pitch += dy;

    
}

void Plane::UpdateBarrelRoll(float dt)
{
    bool spaceDown = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
    if (spaceDown && !prevSpaceDown && !isRolling)
    {
        isRolling = true;
        rollTimer = 0.0f;
    }
    prevSpaceDown = spaceDown;

    if (isRolling)
    {
        rollTimer += dt;
        float t = rollTimer / rollDuration;
        if (t >= 1.0f) { t = 1.0f; isRolling = false; }
        rollAngle = t * XM_2PI;
    }
    else
    {
        rollAngle = 0.0f;
    }
}

void Plane::UpdateOrientation(float dt)
{
    float t = 1.0f - expf(-turnSmoothSpeed * dt);

    // バレルロール + 左右傾き を合成
    float finalRoll = rollAngle + tiltRoll;

    XMVECTOR targetRotation =
        XMQuaternionRotationRollPitchYaw(pitch, yaw, finalRoll);

    currentRotation = XMQuaternionSlerp(currentRotation, targetRotation, t);
    currentRotation = XMQuaternionNormalize(currentRotation);

    // カメラは傾きの影響を受けない（TPS視点の安定化）
    XMVECTOR targetCameraRotation =
        XMQuaternionRotationRollPitchYaw(pitch, yaw, 0.0f);

    cameraRotation = XMQuaternionSlerp(cameraRotation, targetCameraRotation, t);
    cameraRotation = XMQuaternionNormalize(cameraRotation);
}

void Plane::UpdateMovement(float dt)
{
    XMMATRIX rotMat = XMMatrixRotationQuaternion(currentRotation);
    XMVECTOR forwardV = XMVector3TransformNormal(XMVectorSet(0, 0, 1, 0), rotMat);
    XMVECTOR rightV = XMVector3TransformNormal(XMVectorSet(1, 0, 0, 0), rotMat);

    XMFLOAT3 forward, right;
    XMStoreFloat3(&forward, forwardV);
    XMStoreFloat3(&right, rightV);

    isBoosting = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;

    float speed = baseSpeed;
    if (isBoosting) speed *= boostMultiplier;
    float moveAmount = speed * dt;

    bool moveLeft = (GetAsyncKeyState('A') & 0x8000) != 0;
    bool moveRight = (GetAsyncKeyState('D') & 0x8000) != 0;

    // --- 左右移動による傾き（ロール角） ---
    float targetTilt = 0.0f;

    // DirectX のロール規則に合わせる
    if (moveLeft)  targetTilt = tiltMax;   // 左に傾く（左翼が下がる）→ 正
    if (moveRight) targetTilt = -tiltMax;   // 右に傾く（右翼が下がる）→ 負

    float t = 1.0f - expf(-tiltSmooth * dt);
    tiltRoll = tiltRoll + (targetTilt - tiltRoll) * t;

    // --- 実際の移動 ---
    if (GetAsyncKeyState('W') & 0x8000) {
        position.x += forward.x * moveAmount;
        position.y += forward.y * moveAmount;
        position.z += forward.z * moveAmount;
    }
    if (GetAsyncKeyState('S') & 0x8000) {
        position.x -= forward.x * moveAmount;
        position.y -= forward.y * moveAmount;
        position.z -= forward.z * moveAmount;
    }
    if (moveRight) {
        position.x += right.x * moveAmount;
        position.z += right.z * moveAmount;
    }
    if (moveLeft) {
        position.x -= right.x * moveAmount;
        position.z -= right.z * moveAmount;
    }
}

void Plane::Update(float dt)
{
    UpdateBarrelRoll(dt);
    UpdateOrientation(dt);
    UpdateMovement(dt);
}