#include "Enemy.h"

void Enemy::Update(float dt)
{
    // 今向かっている目標地点を決定
    XMFLOAT3 target = movingToEnd ? patrolEnd : patrolStart;

    XMVECTOR pos = XMLoadFloat3(&position);
    XMVECTOR tgt = XMLoadFloat3(&target);
    XMVECTOR toTarget = tgt - pos;

    float dist = XMVectorGetX(XMVector3Length(toTarget));

    if (dist > 0.0001f)
    {
        XMVECTOR dir = XMVector3Normalize(toTarget);
        float moveAmount = speed * dt;

        if (moveAmount >= dist)
        {
            // 今フレームで目標地点に到達 → ピタリと合わせて折り返す
            position = target;
            movingToEnd = !movingToEnd;
        }
        else
        {
            XMVECTOR newPos = pos + dir * moveAmount;
            XMStoreFloat3(&position, newPos);
        }

        // 進行方向を向くように回転を更新（Planeと同じyaw計算方式）
        XMFLOAT3 dirF;
        XMStoreFloat3(&dirF, dir);
        float yaw = atan2f(dirF.x, dirF.z);
        rotation = XMQuaternionRotationRollPitchYaw(0.0f, yaw, 0.0f);
    }

}

bool Enemy::CheckHit(const XMFLOAT3& bulletPos, float bulletRadius) const
{
    if (isDestroyed) return false;

    // 弾の位置を「敵中心からの相対座標」に変換
    XMVECTOR bulletPosV = XMLoadFloat3(&bulletPos);
    XMVECTOR enemyPosV = XMLoadFloat3(&position);
    XMVECTOR relative = bulletPosV - enemyPosV;

    // 敵の向きの「逆回転」をかけて、敵のローカル空間に変換する
    XMVECTOR invRotation = XMQuaternionInverse(rotation);
    XMVECTOR localPos = XMVector3Rotate(relative, invRotation);

    XMFLOAT3 local;
    XMStoreFloat3(&local, localPos);

    // ローカル空間での範囲チェック（弾の半径ぶん判定を広げる）
    return (fabsf(local.x) <= halfExtent.x + bulletRadius) &&
        (fabsf(local.y) <= halfExtent.y + bulletRadius) &&
        (fabsf(local.z) <= halfExtent.z + bulletRadius);
}