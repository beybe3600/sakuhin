#pragma once
#include<DirectXMath.h>
using namespace DirectX;

class Camera
{
public:
    XMFLOAT3 position;
    XMMATRIX viewMatrix;
    float distance = 9.0f;              // 手動ズーム(Zoom())で操作する基準距離
    float boostExtraDistance = 4.0f;     // ブースト中に追加で離れる距離
    float boostSmoothSpeed = 5.0f;       // 距離変化の滑らかさ


    // カメラ自身の追従の遅れ具合（小さいほど遅れが大きく、動いている感が強い）
    float positionSmoothSpeed = 4.0f;
    float rotationSmoothSpeed = 3.0f;

    void FollowTarget(const XMFLOAT3& targetPos, XMVECTOR targetRotation, float dt, bool isBoosting);
    void Zoom(float delta);
    XMMATRIX GetViewMatrix() const;

private:
    XMVECTOR smoothedRotation = XMQuaternionIdentity(); // カメラ自身の遅延した向き
    bool initialized = false;
    float currentBoostOffset = 0.0f;
};