#include "Plane.h"
#include <xpolymorphic_allocator.h>

void Plane::OnMouseDelta(int dx, int dy)
{
    // Raw Inputの相対移動量(カウント)。カーソル位置を使わないので、画面端で止まらず、外から戻っても跳ねない
    AddAimInput(dx * mouseSensitivity, dy * mouseSensitivity);
}

void Plane::AddAimInput(float dYaw, float dPitch)
{
    yaw += dYaw;
    pitch += dPitch;

    const float limit = XM_PIDIV2 - 0.1f; // 約80度で頭打ち
    if (pitch > limit) pitch = limit;
    if (pitch < -limit) pitch = -limit;
}

bool Plane::TryStartRoll()
{
    if (isRolling || rollCooldownTimer > 0.0f) return false;

    isRolling = true;
    rollTimer = 0.0f;
    rollCooldownTimer = rollCooldown;

    // 始めた瞬間の傾き方向に合わせて回転方向を決定
    const float deadzone = 0.05f; // ほぼ水平とみなす範囲
    // 傾いている向きへそのまま回し続ける。tiltRollの符号はbankSignの
    // 影響を受けるので、ここは符号をそのまま採るだけでよい
    if (tiltRoll > deadzone)
    {
        rollDirection = 1.0f;  // 左に傾いている → 左回転で継続
    }
    else if (tiltRoll < -deadzone)
    {
        rollDirection = -1.0f; // 右に傾いている → 右回転で継続
    }
    // ほぼ水平な場合は、rollDirectionを変更せず前回の方向を維持
    return true;
}

void Plane::UpdateBarrelRoll(float dt)
{
    if (rollCooldownTimer > 0.0f) rollCooldownTimer -= dt;

    bool spaceDown = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
    if (spaceDown && !prevSpaceDown) TryStartRoll();
    prevSpaceDown = spaceDown;

    AdvanceBarrelRoll(dt);
}

void Plane::AdvanceBarrelRoll(float dt)
{
    if (isRolling)
    {
        rollTimer += dt;
        float t = rollTimer / rollDuration;
        if (t >= 1.0f) { t = 1.0f; isRolling = false; }
        rollAngle = rollDirection * t * XM_2PI; // 方向を反映
    }
    else
    {
        rollAngle = 0.0f;
    }
}

void Plane::UpdateBank(float dt)
{
    // バレルロール中は傾きを凍結する(既存の仕様通り)。
    // 凍結された値はApplyBankTurnがそのまま使うので、ロール中も旋回は継続する。
    if (isRolling) return;

    const bool moveLeft = (GetAsyncKeyState('A') & 0x8000) != 0;
    const bool moveRight = (GetAsyncKeyState('D') & 0x8000) != 0;

    float targetTilt = 0.0f;
    if (moveLeft)  targetTilt = bankSign * tiltMax;
    if (moveRight) targetTilt = -bankSign * tiltMax;

    const float t = 1.0f - expf(-tiltSmooth * dt);
    tiltRoll += (targetTilt - tiltRoll) * t;
}

void Plane::ApplyBankTurn(float dt)
{
    // 傾いているぶんだけ機首が回り込む(協調旋回)。
    // 使うのはtiltRollだけで、バレルロールのrollAngleは混ぜない。
    // 混ぜると1回転するあいだに機首が振り回されてしまう。
    //
    // tiltRollが正=左バンクで、左旋回はyawが減る向きなので符号を反転する。
    const float delta = -bankTurnRate * sinf(tiltRoll) * dt;

    // yawとappliedYawの両方へ同じ量を足す。
    // この2つの差がマウス入力の溜めと角速度制限を成り立たせているので、
    // 差を保ったまま動かせば、操作の手触りを壊さずに機体ごと向きが回る。
    // 片方だけに足すと、制限側が差分を食って旋回が効かなくなる。
    yaw += delta;
    appliedYaw += delta;
}

void Plane::UpdateOrientation(float dt)
{
    float t = 1.0f - expf(-turnSmoothSpeed * dt);

    // ★入力の溜め込みを制限する。
    //   これが無いと、マウスを勢いよく振ったぶんが全部残り、
    //   手を止めたあとも機体が延々と回り続けてしまう。
    yaw   = (std::max)(appliedYaw   - maxLookAhead, (std::min)(appliedYaw   + maxLookAhead, yaw));
    pitch = (std::max)(appliedPitch - maxLookAhead, (std::min)(appliedPitch + maxLookAhead, pitch));

    // ★角速度に上限をかける。マウスを大きく振っても一定以上速く回らない。
    //   感度を下げる方式と違い、小さな操作の精度は落ちない。
    float maxStep = maxTurnRate * dt;
    appliedYaw   += (std::max)(-maxStep, (std::min)(maxStep, yaw   - appliedYaw));
    appliedPitch += (std::max)(-maxStep, (std::min)(maxStep, pitch - appliedPitch));

    // --- 操縦(yaw/pitch)だけをSlerpで滑らかに追従 ---
    XMVECTOR targetSteering = XMQuaternionRotationRollPitchYaw(appliedPitch, appliedYaw, 0.0f);
    steeringRotation = XMQuaternionSlerp(steeringRotation, targetSteering, t);
    steeringRotation = XMQuaternionNormalize(steeringRotation);

    // --- ロール(バレルロール+左右傾き)は毎フレーム正確な値をそのまま反映 ---
    float finalRoll = rollAngle + tiltRoll;
    XMVECTOR rollQuat = XMQuaternionRotationRollPitchYaw(0.0f, 0.0f, finalRoll);

    // ロール→操縦の順で合成（ロールは機体ローカル軸として先に適用）
    currentRotation = XMQuaternionMultiply(rollQuat, steeringRotation);
    currentRotation = XMQuaternionNormalize(currentRotation);

    // カメラはロールの影響を受けない（操縦部分のみを使う）
    cameraRotation = steeringRotation;
}
void Plane::UpdateMovement(float dt)
{
    XMMATRIX rotMat = XMMatrixRotationQuaternion(currentRotation);
    XMVECTOR forwardV = XMVector3TransformNormal(XMVectorSet(0, 0, 1, 0), rotMat);
    XMFLOAT3 forward;
    XMStoreFloat3(&forward, forwardV);

    isBoosting = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;

    const float fadeInSpeed = 6.0f;
    const float fadeOutSpeed = 3.0f;

    if (isBoosting)
        boostBlurIntensity = (std::min)(boostBlurIntensity + dt * fadeInSpeed, 1.0f);
    else
        boostBlurIntensity = (std::max)(boostBlurIntensity - dt * fadeOutSpeed, 0.0f);

    speedLineTime += dt * (isBoosting ? 1.0f : 0.4f);

    if (isBoosting)
    {
        smokeSpawnTimer += dt;
        while (smokeSpawnTimer >= smokeSpawnInterval)
        {
            smokeSpawnTimer -= smokeSpawnInterval;

            XMMATRIX rotMat = XMMatrixRotationQuaternion(currentRotation);
            XMVECTOR backwardLocal = XMVectorSet(0.0f, -0.1f, -0.6f, 0.0f);
            XMVECTOR backwardWorld = XMVector3TransformNormal(backwardLocal, rotMat);

            XMFLOAT3 offset;
            XMStoreFloat3(&offset, backwardWorld);

            SmokeParticle sp;
            sp.pos = { position.x + offset.x, position.y + offset.y, position.z + offset.z };
            sp.life = 0.0f;
            sp.maxLife = 0.6f;
            sp.size = 0.25f;
            smokeParticles.push_back(sp);
        }
    }
    else
    {
        smokeSpawnTimer = 0.0f;
    }

    for (auto& p : smokeParticles)
        p.life += dt;

    smokeParticles.erase(
        std::remove_if(smokeParticles.begin(), smokeParticles.end(),
            [](const SmokeParticle& p) { return p.life >= p.maxLife; }),
        smokeParticles.end());

    float speed = baseSpeed;
    if (isBoosting) speed *= boostMultiplier;
    float moveAmount = speed * dt;

    // A/Dは旋回専用になったのでここでは読まない(UpdateBankが扱う)
    // Sの後退は廃止。速度が機首方向を向くと排気が前へ飛ぶため

    // --- 移動量の集計 ---
    XMFLOAT3 moveDelta = { 0.0f, 0.0f, 0.0f };

    // Shift中はWを押していなくてもブースト速度で前進する
    if (isBoosting || (GetAsyncKeyState('W') & 0x8000)) {
        moveDelta.x += forward.x * moveAmount;
        moveDelta.y += forward.y * moveAmount;
        moveDelta.z += forward.z * moveAmount;
    }
    else {
        // 未操作でも機体は止まらず、低速で前進し続ける
        float idleAmount = idleSpeed * dt;
        moveDelta.x += forward.x * idleAmount;
        moveDelta.y += forward.y * idleAmount;
        moveDelta.z += forward.z * idleAmount;
    }
    position.x += moveDelta.x;
    position.y += moveDelta.y;
    position.z += moveDelta.z;

    if (position.y < minAltitude)
    {
        position.y = minAltitude;
    }
    else if (position.y > hardMaxAltitude)
    {
        // maxAltitudeより上は危険空域として通す。ここは突き抜け防止の最後の壁
        position.y = hardMaxAltitude;
    }

    // --- 速度ベクトルを保存 ---
    if (dt > 0.0001f)
    {
        velocity.x = moveDelta.x / dt;
        velocity.y = moveDelta.y / dt;
        velocity.z = moveDelta.z / dt;
    }
}
XMVECTOR Plane::GetAimDirection() const
{
    // Slerpによる遅延を挟まず、制限適用後の角度から直接方向を計算する。
    // 生のyaw/pitchを使うと、上限で機体が追いつく前の最大34度先を狙ってしまう。
    XMVECTOR aimRotation = XMQuaternionRotationRollPitchYaw(appliedPitch, appliedYaw, 0.0f);
    XMMATRIX rotMat = XMMatrixRotationQuaternion(aimRotation);
    return XMVector3TransformNormal(XMVectorSet(0, 0, 1, 0), rotMat);
}

void Plane::UpdateAutoPilot(float dt, float scale)
{
    // ★pitchは0のまま固定する。
    //   カメラのup軸を(0,1,0)に保ち、ゲーム開始時の継ぎ目をなくすため。
    pitch = 0.0f;
    yaw += autoPilotYawRate * scale * dt;

    // 旋回方向へバンクさせる。A/D操作時と同じtiltRollを使う。
    // scaleを掛けているので、減速するにつれて水平に戻る。
    float targetTilt = ((autoPilotYawRate > 0.0f) ? -tiltMax : tiltMax) * scale;
    float t = 1.0f - expf(-tiltSmooth * dt);
    tiltRoll += (targetTilt - tiltRoll) * t;

    UpdateOrientation(dt); // 姿勢の合成は既存のものをそのまま使う

    // 前進。キー入力は一切読まない
    XMMATRIX rotMat = XMMatrixRotationQuaternion(currentRotation);
    XMVECTOR forwardV = XMVector3TransformNormal(XMVectorSet(0, 0, 1, 0), rotMat);
    XMFLOAT3 forward;
    XMStoreFloat3(&forward, forwardV);

    float speedNow = autoPilotSpeed * scale;
    position.x += forward.x * speedNow * dt;
    position.y += forward.y * speedNow * dt;
    position.z += forward.z * speedNow * dt;

    velocity = { forward.x * speedNow, forward.y * speedNow, forward.z * speedNow };

    isBoosting = false; // タイトル中は炎・煙・ズームブラーを出さない
}

void Plane::UpdateFlyOff(float dt, float speed)
{
    // 旋回は止めたまま、機首の上下と傾きだけを水平へ戻す
    pitch += (0.0f - pitch) * (1.0f - expf(-2.0f * dt));
    tiltRoll += (0.0f - tiltRoll) * (1.0f - expf(-tiltSmooth * dt));
    // タイトルのロール中にEnterを押されても、回りかけのまま止まらないよう最後まで回す
    AdvanceBarrelRoll(dt);

    UpdateOrientation(dt);

    XMMATRIX rotMat = XMMatrixRotationQuaternion(currentRotation);
    XMVECTOR forwardV = XMVector3TransformNormal(XMVectorSet(0, 0, 1, 0), rotMat);
    XMFLOAT3 forward;
    XMStoreFloat3(&forward, forwardV);

    position.x += forward.x * speed * dt;
    position.y += forward.y * speed * dt;
    position.z += forward.z * speed * dt;
    if (position.y < minAltitude) position.y = minAltitude;

    velocity = { forward.x * speed, forward.y * speed, forward.z * speed };

    isBoosting = false;   // 炎は排気コーンの出力で出す。ズームブラー・煙はプレイ中だけ
    boostBlurIntensity = (std::max)(boostBlurIntensity - dt * 3.0f, 0.0f);
}

void Plane::UpdateTitleCombat(float dt, const XMFLOAT3& desiredDir, float speed, bool startRoll)
{
    // ---- ロール。Spaceの代わりにstartRollで始める ----
    if (rollCooldownTimer > 0.0f) rollCooldownTimer -= dt;
    if (startRoll) TryStartRoll();
    AdvanceBarrelRoll(dt);

    // ---- 向かいたい方向をyaw/pitchの目標へ ----
    // 前方+Zをpitch→yawで回す流儀(UpdateOrientationのRollPitchYaw)なので、pitchは正で機首下げになる
    const float horiz = sqrtf(desiredDir.x * desiredDir.x + desiredDir.z * desiredDir.z);
    const float targetYaw   = atan2f(desiredDir.x, desiredDir.z);
    const float targetPitch = atan2f(-desiredDir.y, horiz);

    // yawは旋回のたびに積み上がって±πを超えるので、今の角度からの差を-π～πに畳んで足す。
    // 畳まないと、すぐ右にいる目標へ左から一周して向かうことがある
    const float yawDiff = remainderf(targetYaw - appliedYaw, XM_2PI);
    yaw = appliedYaw + yawDiff;
    const float limit = XM_PIDIV2 - 0.1f;
    pitch = (std::max)(-limit, (std::min)(limit, targetPitch));
    // 溜め(maxLookAhead)と角速度(maxTurnRate)の上限はUpdateOrientationがかける

    // ---- 曲がる量に応じたバンク。ロール中は凍結する(UpdateBankと同じ) ----
    if (!isRolling)
    {
        // yawが増える(右旋回)ときはtiltRollを負に倒す。ApplyBankTurn・UpdateAutoPilotと同じ向き
        const float k = (std::max)(-1.0f, (std::min)(1.0f, yawDiff / (std::max)(titleBankFullAngle, 0.01f)));
        const float targetTilt = -tiltMax * k;
        tiltRoll += (targetTilt - tiltRoll) * (1.0f - expf(-tiltSmooth * dt));
    }

    UpdateOrientation(dt);

    // ---- 前進。速度の切り替えは滑らかに ----
    titleSpeed += (speed - titleSpeed) * (1.0f - expf(-titleSpeedSmooth * dt));

    XMMATRIX rotMat = XMMatrixRotationQuaternion(currentRotation);
    XMVECTOR forwardV = XMVector3TransformNormal(XMVectorSet(0, 0, 1, 0), rotMat);
    XMFLOAT3 forward;
    XMStoreFloat3(&forward, forwardV);

    position.x += forward.x * titleSpeed * dt;
    position.y += forward.y * titleSpeed * dt;
    position.z += forward.z * titleSpeed * dt;
    if (position.y < minAltitude)          position.y = minAltitude;
    else if (position.y > hardMaxAltitude) position.y = hardMaxAltitude;

    velocity = { forward.x * titleSpeed, forward.y * titleSpeed, forward.z * titleSpeed };

    isBoosting = false;   // 炎・煙・ズームブラーはプレイ中だけ(UpdateAutoPilotと同じ)
    boostBlurIntensity = (std::max)(boostBlurIntensity - dt * 3.0f, 0.0f);
}

void Plane::UpdateFalling(float dt)
{
    isBoosting = false;
    boostBlurIntensity = (std::max)(boostBlurIntensity - dt * 3.0f, 0.0f);

    // 操縦は効かないので、撃墜時の速度に重力と空気抵抗だけを掛ける
    const float drag = expf(-fallDrag * dt);
    velocity.x *= drag;
    velocity.z *= drag;
    velocity.y -= fallGravity * dt;

    position.x += velocity.x * dt;
    position.y += velocity.y * dt;
    position.z += velocity.z * dt;

    // 機首を進行方向へ寄せる。今の機首から速度の向きへの回転を、1フレームぶんだけ掛ける
    XMVECTOR rot = currentRotation;
    XMVECTOR velV = XMLoadFloat3(&velocity);
    if (XMVectorGetX(XMVector3LengthSq(velV)) > 0.01f)
    {
        XMVECTOR nose = XMVector3Rotate(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), rot);
        XMVECTOR target = XMVector3Normalize(velV);
        XMVECTOR axis = XMVector3Cross(nose, target);
        float s = XMVectorGetX(XMVector3Length(axis));
        float c = XMVectorGetX(XMVector3Dot(nose, target));
        if (s > 1e-4f)
        {
            float step = (std::min)(atan2f(s, c), fallNoseDownSpeed * dt);
            // ワールド軸まわりの回転なので、今の姿勢の後ろから掛ける
            rot = XMQuaternionMultiply(rot, XMQuaternionRotationAxis(XMVectorScale(axis, 1.0f / s), step));
        }
    }

    // きりもみ。撃墜時に傾いていた向きへ回す。
    // 機体ローカルの前後軸まわりなので、UpdateOrientationのロールと同じく前から掛ける
    const float spinDir = (tiltRoll >= 0.0f) ? 1.0f : -1.0f;
    XMVECTOR spin = XMQuaternionRotationRollPitchYaw(0.0f, 0.0f, spinDir * fallSpinSpeed * dt);
    currentRotation = XMQuaternionNormalize(XMQuaternionMultiply(spin, rot));
}

void Plane::Update(float dt)
{
    UpdateBarrelRoll(dt);
    UpdateBank(dt);       // A/Dから傾きを作る
    ApplyBankTurn(dt);    // 傾きを旋回へ還元する。オートパイロットからは呼ばない
    UpdateOrientation(dt);
    UpdateMovement(dt);
}