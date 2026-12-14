#include "Camera.h"
#include <algorithm>
#include <cmath>

namespace
{
    // 角度を -π～π に収める。yawは回り続けるので、差を取るときは必ずこれを通す
    float WrapPi(float a)
    {
        a = fmodf(a + XM_PI, XM_2PI);
        if (a < 0.0f) a += XM_2PI;
        return a - XM_PI;
    }

    // 照準の向きを水平角と仰角(上向きが正)に分ける
    void AimToAngles(FXMVECTOR aimDir, float& yaw, float& pitch)
    {
        XMFLOAT3 f;
        XMStoreFloat3(&f, XMVector3Normalize(aimDir));
        yaw = atan2f(f.x, f.z);
        pitch = asinf((std::max)(-1.0f, (std::min)(1.0f, f.y)));
    }

    // 水平角・仰角からロールなしの姿勢を作る。
    // RollPitchYawのpitchは正で機首下げなので、仰角の符号を反転して渡す
    XMVECTOR AnglesToRotation(float yaw, float pitch)
    {
        return XMQuaternionRotationRollPitchYaw(-pitch, yaw, 0.0f);
    }

    // デッドゾーン付きの追従で、このフレームに動かす量(符号付き)を返す。左右・上下で共通。
    // diff: 目標 - 今の角度。デッドゾーン内はrecenterSpeedでゆっくり寄せ、超えた分はfollowSpeedで追う
    float DeadzoneStep(float diff, float deadzone, float followSpeed, float recenterSpeed, float dt)
    {
        const float ad = fabsf(diff);
        float step = ad * (1.0f - expf(-recenterSpeed * dt));
        if (ad > deadzone)
            step += (ad - deadzone) * (1.0f - expf(-followSpeed * dt));
        // dtが大きいフレームでも行き過ぎない
        step = (std::min)(step, ad);
        return copysignf(step, diff);
    }
}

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

void Camera::ComputeLagLimits(float dist, float& yawLimit, float& pitchUpLimit, float& pitchDownLimit) const
{
    // 遅れたぶんだけ機体は画面中央から離れる。画面の端までの角度から余白を引いた分までしか遅れさせない
    const float halfV = XMConvertToRadians(fovY) * 0.5f;
    const float halfH = atanf(tanf(halfV) * aspect);
    const float margin = XMConvertToRadians(screenMarginDeg);
    // 自機は高さのぶんだけ中央より下に映っている
    const float framing = atan2f(heightOffset, (std::max)(dist, 0.001f));

    yawLimit = (std::max)(0.0f, (std::min)(yawMaxLag, halfH - margin));
    // 機首上げ:機体は下へ寄る。下端までの残りは halfV - framing
    pitchUpLimit = (std::max)(0.0f, (std::min)(pitchMaxLag, halfV - framing - margin));
    // 機首下げ:機体は上へ寄る。上端までの残りは halfV + framing
    pitchDownLimit = (std::max)(0.0f, (std::min)(pitchMaxLag, halfV + framing - margin));
}

void Camera::ApplyFollowPose(FXMVECTOR tpos, FXMVECTOR aimDir, float dist)
{
    const XMVECTOR camRot = AnglesToRotation(camYaw, camPitch);
    const XMVECTOR up = XMVector3Rotate(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), camRot);
    const XMVECTOR eye = tpos + XMVector3Rotate(XMVectorSet(0.0f, heightOffset, -dist, 0.0f), camRot);
    // 注視点はレティクル。機体ではなく照準の先を見るので、機体は遅れたぶんだけ画面内を動く
    const XMVECTOR lookAt = tpos + XMVector3Normalize(aimDir) * aimDistance;

    // upと視線のずれは遅れの上限(最大でも約30度)までなので、平行にはならない
    viewMatrix = XMMatrixLookAtLH(eye, lookAt, up);

    XMStoreFloat3(&position, eye);
    XMStoreFloat3(&followEye, eye);
    XMStoreFloat3(&followLookAt, lookAt);
    XMStoreFloat3(&followUp, up);
    // 後方確認へ入った瞬間にupが飛ばないよう、今の向きを引き継いでおく
    smoothedRotation = camRot;
    debugCamDistance = dist;
}

void Camera::FollowTarget(const XMFLOAT3& targetPos, FXMVECTOR aimDir, float dt, bool isBoosting,
                          bool lookBack)
{
    const XMVECTOR tpos = XMLoadFloat3(&targetPos);

    float tYaw, tPitch;
    AimToAngles(aimDir, tYaw, tPitch);

    // --- 後方確認 ---
    // 下の追従処理は「後ろから追いかける」前提なので通さない。
    if (lookBack)
    {
        const XMVECTOR targetRotation = AnglesToRotation(tYaw, tPitch);
        XMVECTOR eye = tpos + XMVector3Rotate(
            XMVectorSet(0.0f, lookBackHeight, lookBackDistance, 0.0f), targetRotation);
        XMVECTOR lookAt = tpos + XMVector3Rotate(
            XMVectorSet(0.0f, 0.0f, -lookBehindDistance, 0.0f), targetRotation);

        float rotT = 1.0f - expf(-rotationSmoothSpeed * dt);
        smoothedRotation = XMQuaternionNormalize(
            XMQuaternionSlerp(smoothedRotation, targetRotation, rotT));
        XMVECTOR up = XMVector3Rotate(XMVectorSet(0, 1, 0, 0), smoothedRotation);

        XMStoreFloat3(&position, eye);
        // 後方確認中に決着しても、Resultが今の視線から補間を始められるようにする
        XMStoreFloat3(&followLookAt, lookAt);
        XMStoreFloat3(&followUp, up);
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

    const float desiredDist = distance + currentBoostOffset;

    if (!initialized)
    {
        camYaw = tYaw;
        camPitch = tPitch;
        initialized = true;
        ApplyFollowPose(tpos, aimDir, desiredDist);
        debugYawLag = debugPitchLag = 0.0f;
        return;
    }

    // --- 距離：前フレームのカメラ位置から測る ---
    // 機体が前進して開いた分がここに現れるので、加速するほど自然に離れる。
    // 高さ方向の成分を除くのは、向きが変わっても距離が縮んだと誤認しないため
    const XMVECTOR prevRot = AnglesToRotation(camYaw, camPitch);
    const XMVECTOR prevUp = XMVector3Rotate(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), prevRot);
    const XMVECTOR toCam = XMLoadFloat3(&followEye) - tpos;
    const XMVECTOR toCamFlat = toCam - prevUp * XMVector3Dot(toCam, prevUp);
    const float currentDist = XMVectorGetX(XMVector3Length(toCamFlat));

    const float distT = 1.0f - expf(-positionSmoothSpeed * dt);
    float newDist = currentDist + (desiredDist - currentDist) * distT;
    newDist = (std::max)(desiredDist * minDistanceRatio,
              (std::min)(desiredDist * maxDistanceRatio, newDist));

    float yawLimit, pitchUpLimit, pitchDownLimit;
    ComputeLagLimits(newDist, yawLimit, pitchUpLimit, pitchDownLimit);
    debugYawLimit = yawLimit;
    debugPitchUpLimit = pitchUpLimit;
    debugPitchDownLimit = pitchDownLimit;

    // --- 左右：デッドゾーン内はゆっくり中央へ、超えた分は速く追う ---
    {
        const float dy = WrapPi(tYaw - camYaw);
        camYaw = WrapPi(camYaw + DeadzoneStep(dy, yawDeadzone, yawFollowSpeed, yawRecenterSpeed, dt));

        // 上限:機体が画面の横へ抜けないように
        const float rest = WrapPi(tYaw - camYaw);
        if (fabsf(rest) > yawLimit)
            camYaw = WrapPi(tYaw - copysignf(yawLimit, rest));
    }

    // --- 上下：左右と同じデッドゾーン。中では機体が画面内を上下し、背中・おなかが見える ---
    {
        camPitch += DeadzoneStep(tPitch - camPitch, pitchDeadzone, pitchFollowSpeed, pitchRecenterSpeed, dt);
        // 機首上げではカメラが下に残る(camPitch < tPitch)。上げ・下げで画面端までの余裕が違うので別々に抑える
        camPitch = (std::max)(tPitch - pitchUpLimit, (std::min)(tPitch + pitchDownLimit, camPitch));
    }

    debugYawLag = WrapPi(tYaw - camYaw);
    debugPitchLag = tPitch - camPitch;

    ApplyFollowPose(tpos, aimDir, newDist);
}

void Camera::SnapToSteadyState(const XMFLOAT3& targetPos, FXMVECTOR aimDir, float speed)
{
    // 向きは照準と一致し、距離は速度に応じた遅れのぶん伸びた状態。
    // 距離の追従は d' = (d + v·dt) + (D - d - v·dt)·k·dt なので、釣り合うのは d = D + v / k
    AimToAngles(aimDir, camYaw, camPitch);
    currentBoostOffset = 0.0f;
    wasLookingBack = false;
    initialized = true;

    const float k = (std::max)(positionSmoothSpeed, 0.001f);
    float dist = distance + (std::max)(0.0f, speed) / k;
    dist = (std::max)(distance * minDistanceRatio, (std::min)(distance * maxDistanceRatio, dist));

    debugYawLag = debugPitchLag = 0.0f;
    ApplyFollowPose(XMLoadFloat3(&targetPos), aimDir, dist);
}

void Camera::SetPose(const XMFLOAT3& eye, const XMFLOAT3& lookAt, const XMFLOAT3& up)
{
    position = eye;

    XMVECTOR eyeV = XMLoadFloat3(&eye);
    XMVECTOR lookV = XMLoadFloat3(&lookAt);
    XMVECTOR upV = XMVector3Normalize(XMLoadFloat3(&up));
    viewMatrix = XMMatrixLookAtLH(eyeV, lookV, upV);
}

void Camera::Zoom(float delta)
{
    distance -= delta;
    distance = (std::max)(6.0f, (std::min)(40.0f, distance));
}

void Camera::UpdateFov(float speedRatio, float dt, bool atTopSpeed)
{
    speedRatio = (std::max)(0.0f, (std::min)(1.0f, speedRatio));
    float targetFov = fovNormal + (fovBoost - fovNormal) * speedRatio;
    float t = 1.0f - expf(-fovSmoothSpeed * dt);
    fovY += (targetFov - fovY) * t;
    UpdateFovKick(atTopSpeed, dt);
}

void Camera::UpdateFovTo(float targetDeg, float dt)
{
    float t = 1.0f - expf(-fovSmoothSpeed * dt);
    fovY += (targetDeg - fovY) * t;
    // 演出中は最高速の段を畳む。決着の瞬間に段が残ったまま固まらないようにする
    UpdateFovKick(false, dt);
}

void Camera::UpdateFovKick(bool on, float dt)
{
    // 広げるときは一気に、戻すときはゆっくり。速さを分けて「ボッ」と広がる感じを出す
    const float speed = on ? fovKickInSpeed : fovKickOutSpeed;
    const float target = on ? 1.0f : 0.0f;
    fovKick01 += (target - fovKick01) * (1.0f - expf(-speed * dt));
}
