#include "Camera.h"
#include <algorithm>
#include "Plane.h"

XMMATRIX Camera::GetViewMatrix() const
{
    return viewMatrix * shakeMatrix;
}

void Camera::AddShake(float amount)
{
    shake = (std::min)(shake + amount, shakeMax);
}

void Camera::UpdateShake(float dt)
{
    shakeTime += dt;
    shake *= expf(-shakeDecay * dt);
    if (shake < 0.001f)
    {
        shake = 0.0f;
        shakeMatrix = XMMatrixIdentity();
        return;
    }

    // 周期が整数比にならない周波数を組み合わせ、同じ軌跡を繰り返さないようにする。
    // 乱数を使わないので、同じ被弾なら同じ揺れ方になる
    const float ox = sinf(shakeTime * 33.7f) * shake * shakeTranslate;
    const float oy = sinf(shakeTime * 47.3f) * shake * shakeTranslate;
    const float pitch = sinf(shakeTime * 41.9f + 0.7f) * shake * shakeRotate;
    const float yaw   = sinf(shakeTime * 29.3f + 1.9f) * shake * shakeRotate;

    // 視点を(ox, oy)だけずらす = 世界を逆向きにずらす
    shakeMatrix = XMMatrixTranslation(-ox, -oy, 0.0f) *
                  XMMatrixRotationRollPitchYaw(pitch, yaw, 0.0f);
}

void Camera::FollowTarget(const XMFLOAT3& targetPos, XMVECTOR targetRotation, float dt, bool isBoosting,
                          bool lookBack)
{
    XMVECTOR tpos = XMLoadFloat3(&targetPos);

    // --- 後方確認 ---
    // 下の追従処理は「後ろから追いかける」前提なので通さない。
    // 前方に置くと距離の遅れが逆に効いて機体に詰め寄られ、
    // 真後ろとの角度も180度になってmaxFollowAngleの補正が破綻するため。
    if (lookBack)
    {
        XMVECTOR eye = tpos + XMVector3Rotate(
            XMVectorSet(0.0f, lookBackHeight, lookBackDistance, 0.0f), targetRotation);
        XMVECTOR lookAt = tpos + XMVector3Rotate(
            XMVectorSet(0.0f, 0.0f, -lookBehindDistance, 0.0f), targetRotation);

        // upは前方カメラと同じくロールを含まない操縦姿勢から作る
        float rotT = 1.0f - expf(-rotationSmoothSpeed * dt);
        smoothedRotation = XMQuaternionNormalize(
            XMQuaternionSlerp(smoothedRotation, targetRotation, rotT));
        XMVECTOR up = XMVector3Rotate(XMVectorSet(0, 1, 0, 0), smoothedRotation);

        XMStoreFloat3(&position, eye);
        viewMatrix = XMMatrixLookAtLH(eye, lookAt, up);
        wasLookingBack = true;
        return;
    }

    // 離した瞬間は、前方にいた位置から追従で戻ろうとすると機体をすり抜けるので定位置へ飛ばす
    if (wasLookingBack)
    {
        ResetFollow();
        wasLookingBack = false;
    }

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

    // ★「距離」と「方向」を別々に扱う。
    //   誤差ベクトルを軸に投影して距離差とみなすのは誤りで、
    //   角度がついている間ずっと負の値になり、カメラを機体へ引き寄せてしまう。
    //   （dot(desiredPos - currentPos, camDir) = D(cosθ - 1) ≦ 0）
    XMVECTOR toCam = currentPos - tpos;
    float currentDist = XMVectorGetX(XMVector3Length(toCam));

    XMVECTOR desiredDir = XMVector3Normalize(offset);
    float desiredDist = XMVectorGetX(XMVector3Length(offset));

    XMVECTOR currentDir = (currentDist > 0.001f)
                        ? XMVector3Normalize(toCam)
                        : desiredDir;

    // --- 距離：常に追従する ---
    // 機体が前進して開いた分がここに現れるので、ブースト時の引きは維持される。
    float distT = 1.0f - expf(-positionSmoothSpeed * dt);
    float newDist = currentDist + (desiredDist - currentDist) * distT;
    newDist = (std::max)(desiredDist * minDistanceRatio,
              (std::min)(desiredDist * maxDistanceRatio, newDist));

    // --- 方向：デッドゾーンを超えた角度ぶんだけ回り込む ---
    float cosA = XMVectorGetX(XMVector3Dot(currentDir, desiredDir));
    cosA = (std::max)(-1.0f, (std::min)(1.0f, cosA));
    float angle = acosf(cosA);
    debugFollowAngle = angle;

    float rotateBy = (angle > followDeadzoneAngle)
        ? (angle - followDeadzoneAngle) * (1.0f - expf(-lateralFollowSpeed * dt))
        : angle * (1.0f - expf(-idleFollowSpeed * dt));

    // ★真後ろから離れてよい角度の上限。真上や前方への回り込みを構造的に防ぐ
    float over = angle - rotateBy - maxFollowAngle;
    if (over > 0.0f) rotateBy += over;

    XMVECTOR newDir = currentDir;
    if (angle > 1e-5f && rotateBy > 1e-5f)
    {
        // Weaponのホーミングと同じ手法。回転軸の符号を間違える余地がない
        float t = (std::min)(1.0f, rotateBy / angle);
        newDir = XMVector3Normalize(XMVectorLerp(currentDir, desiredDir, t));
    }

    XMVECTOR newPos = tpos + newDir * newDist;
    debugCamDistance = newDist;

    XMStoreFloat3(&position, newPos);

    float rotT = 1.0f - expf(-rotationSmoothSpeed * dt);
    smoothedRotation = XMQuaternionSlerp(smoothedRotation, targetRotation, rotT);
    smoothedRotation = XMQuaternionNormalize(smoothedRotation);

    XMVECTOR up = XMVector3Rotate(XMVectorSet(0, 1, 0, 0), smoothedRotation);

    // 注視点を画面の上方向へずらし、自機をframingAngleぶん画面下に映す
    float lift = newDist * tanf(XMConvertToRadians(framingAngle));
    viewMatrix = XMMatrixLookAtLH(newPos, tpos + up * lift, up);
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

XMFLOAT3 Camera::ComputeFollowLookAt(const XMFLOAT3& targetPos, XMVECTOR targetRotation) const
{
    // FollowTargetの注視点と同じ式。開始時はカメラが定位置にいるので、距離はオフセットの長さそのもの
    float dist = sqrtf(distance * distance + heightOffset * heightOffset);
    float lift = dist * tanf(XMConvertToRadians(framingAngle));
    XMVECTOR up = XMVector3Rotate(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), targetRotation);
    XMVECTOR lookAt = XMLoadFloat3(&targetPos) + up * lift;

    XMFLOAT3 result;
    XMStoreFloat3(&result, lookAt);
    return result;
}

void Camera::Zoom(float delta)
{
    distance -= delta;
    distance = (std::max)(6.0f, (std::min)(40.0f, distance));
}

void Camera::UpdateFov(float speedRatio, float dt)
{
    speedRatio = (std::max)(0.0f, (std::min)(1.0f, speedRatio));
    float targetFov = fovNormal + (fovBoost - fovNormal) * speedRatio;
    float t = 1.0f - expf(-fovSmoothSpeed * dt);
    fovY += (targetFov - fovY) * t;
}

void Camera::UpdateFovTo(float targetDeg, float dt)
{
    float t = 1.0f - expf(-fovSmoothSpeed * dt);
    fovY += (targetDeg - fovY) * t;
}