#include "Camera.h"
#include <algorithm>
#include "Plane.h"

XMMATRIX Camera::GetViewMatrix() const
{
    return viewMatrix;
}

void Camera::FollowTarget(const XMFLOAT3& targetPos, XMVECTOR targetRotation, float dt, bool isBoosting)
{
    XMVECTOR tpos = XMLoadFloat3(&targetPos);

    // --- ブースト時の追加距離を滑らかに補間 ---
    float targetBoostOffset = isBoosting ? boostExtraDistance : 0.0f;
    float boostT = 1.0f - expf(-boostSmoothSpeed * dt);
    currentBoostOffset += (targetBoostOffset - currentBoostOffset) * boostT;

    float actualDistance = distance + currentBoostOffset; 

    XMVECTOR offsetLocal = XMVectorSet(0.0f, heightOffset, -actualDistance, 0.0f);
    XMVECTOR offset = XMVector3Rotate(offsetLocal, targetRotation);
    XMVECTOR desiredPos = tpos + offset;

    if (!initialized)
    {
        XMStoreFloat3(&position, desiredPos);
        smoothedRotation = targetRotation;
        initialized = true;
    }

    XMVECTOR currentPos = XMLoadFloat3(&position);
    XMVECTOR err = desiredPos - currentPos;

    // ★誤差を「機体→カメラの軸に沿う成分」と「それに垂直な成分」に分解する。
    //   前者は速度による前後の遅れ、後者は旋回で真後ろへ回り込もうとする動き。
    //   両者を分けないと、前後の遅れがデッドゾーンの枠を使い切ってしまい、
    //   直進しているだけで常にデッドゾーンの外側になってしまう。
    XMVECTOR camDir = currentPos - tpos;
    float camLen = XMVectorGetX(XMVector3Length(camDir));

    XMVECTOR moveVec;
    float posT = 1.0f - expf(-positionSmoothSpeed * dt);

    if (camLen > 0.001f)
    {
        camDir = XMVector3Normalize(camDir);

        float axial = XMVectorGetX(XMVector3Dot(err, camDir));
        XMVECTOR axialVec = camDir * axial;   // 距離方向のズレ
        XMVECTOR lateralVec = err - axialVec; // 横方向のズレ
        float lateralLen = XMVectorGetX(XMVector3Length(lateralVec));

        // 距離方向は常に追従する（ブースト時の引きはここで維持される）
        moveVec = axialVec * posT;

        if (lateralLen > followDeadzone)
        {
            // デッドゾーンを超えた分だけ、ゆっくり回り込む
            XMVECTOR excess = XMVector3Normalize(lateralVec) * (lateralLen - followDeadzone);
            moveVec += excess * (1.0f - expf(-lateralFollowSpeed * dt));
        }
        else
        {
            // 範囲内はほぼ動かない（idleFollowSpeed = 0.0f なら完全に静止）
            moveVec += lateralVec * (1.0f - expf(-idleFollowSpeed * dt));
        }
    }
    else
    {
        moveVec = err * posT;
    }

    XMVECTOR newPos = currentPos + moveVec;

    // ★追従が緩いぶん、高速移動中に置いていかれたり、
    //   急旋回で機体の目の前に来たりするのを防ぐ。
    //   初回スナップ時は d == baseDist になるので何も起きず、繋ぎは保たれる。
    float baseDist = sqrtf(heightOffset * heightOffset + actualDistance * actualDistance);
    XMVECTOR toCam = newPos - tpos;
    float camDist = XMVectorGetX(XMVector3Length(toCam));
    if (camDist > 0.001f)
    {
        float clamped = (std::max)(baseDist * minDistanceRatio,
                        (std::min)(baseDist * maxDistanceRatio, camDist));
        newPos = tpos + XMVector3Normalize(toCam) * clamped;
    }

    XMStoreFloat3(&position, newPos);

    float rotT = 1.0f - expf(-rotationSmoothSpeed * dt);
    smoothedRotation = XMQuaternionSlerp(smoothedRotation, targetRotation, rotT);
    smoothedRotation = XMQuaternionNormalize(smoothedRotation);

    XMVECTOR up = XMVector3Rotate(XMVectorSet(0, 1, 0, 0), smoothedRotation);
    viewMatrix = XMMatrixLookAtLH(newPos, tpos, up);
}
void Camera::SetPose(const XMFLOAT3& eye, const XMFLOAT3& lookAt, const XMFLOAT3& up)
{
    position = eye;

    XMVECTOR eyeV = XMLoadFloat3(&eye);
    XMVECTOR lookV = XMLoadFloat3(&lookAt);
    XMVECTOR upV = XMVector3Normalize(XMLoadFloat3(&up));
    viewMatrix = XMMatrixLookAtLH(eyeV, lookV, upV);
}

XMFLOAT3 Camera::ComputeFollowEye(const XMFLOAT3& targetPos, XMVECTOR targetRotation) const
{
    // FollowTargetのdesiredPosと同じ式。ブースト分は含めない（開始時は必ず0のため）
    XMVECTOR offsetLocal = XMVectorSet(0.0f, heightOffset, -distance, 0.0f);
    XMVECTOR offset = XMVector3Rotate(offsetLocal, targetRotation);
    XMVECTOR eye = XMLoadFloat3(&targetPos) + offset;

    XMFLOAT3 result;
    XMStoreFloat3(&result, eye);
    return result;
}

void Camera::Zoom(float delta)
{
    distance -= delta;
    distance = (std::max)(6.0f, (std::min)(40.0f, distance));
}