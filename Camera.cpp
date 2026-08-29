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

    XMVECTOR offsetLocal = XMVectorSet(0.0f, 2.0f, -actualDistance, 0.0f);
    XMVECTOR offset = XMVector3Rotate(offsetLocal, targetRotation);
    XMVECTOR desiredPos = tpos + offset;

    if (!initialized)
    {
        XMStoreFloat3(&position, desiredPos);
        smoothedRotation = targetRotation;
        initialized = true;
    }

    XMVECTOR currentPos = XMLoadFloat3(&position);
    float posT = 1.0f - expf(-positionSmoothSpeed * dt);
    XMVECTOR newPos = XMVectorLerp(currentPos, desiredPos, posT);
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
    XMVECTOR offsetLocal = XMVectorSet(0.0f, 2.0f, -distance, 0.0f);
    XMVECTOR offset = XMVector3Rotate(offsetLocal, targetRotation);
    XMVECTOR eye = XMLoadFloat3(&targetPos) + offset;

    XMFLOAT3 result;
    XMStoreFloat3(&result, eye);
    return result;
}

void Camera::Zoom(float delta)
{
    distance -= delta;
    distance = (std::max)(2.0f, (std::min)(20.0f, distance));
}