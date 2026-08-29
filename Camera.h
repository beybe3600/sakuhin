#pragma once
#include<DirectXMath.h>
using namespace DirectX;

class Camera
{
public:
    XMFLOAT3 position;
    XMMATRIX viewMatrix;
    float distance = 9.0f;              // 手動ズーム(Zoom())で操作する基準距離
    float boostExtraDistance = 7.0f;     // ブースト中に追加で離れる距離
    float boostSmoothSpeed = 8.0f;       // 距離変化の滑らかさ


    // カメラ自身の追従の遅れ具合（小さいほど遅れが大きく、動いている感が強い）
    float positionSmoothSpeed = 4.0f;
    float rotationSmoothSpeed = 3.0f;

    void FollowTarget(const XMFLOAT3& targetPos, XMVECTOR targetRotation, float dt, bool isBoosting);
    void Zoom(float delta);
    XMMATRIX GetViewMatrix() const;

    // タイトル演出用：カメラ位置と注視点を直接指定する。
    // upを省略するとワールド上方向。FollowTargetは機体姿勢からupを作るため、
    // そちらへ渡す途中では合わせたupを明示して継ぎ目が出ないようにする。
    void SetPose(const XMFLOAT3& eye, const XMFLOAT3& lookAt,
                 const XMFLOAT3& up = { 0.0f, 1.0f, 0.0f });

    // ゲーム中の追従カメラが落ち着く位置（FollowTargetのdesiredPosと同じ計算）。
    // タイトルからの移動先にこれを使うことで、ゲーム開始の瞬間にカメラが飛ばない。
    XMFLOAT3 ComputeFollowEye(const XMFLOAT3& targetPos, XMVECTOR targetRotation) const;

private:
    XMVECTOR smoothedRotation = XMQuaternionIdentity(); // カメラ自身の遅延した向き
    bool initialized = false;
    float currentBoostOffset = 0.0f;
};