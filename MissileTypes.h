#pragma once
#include <DirectXMath.h>
using namespace DirectX;

// 飛翔中のミサイル1発ぶん。自機のミサイルも敵のミサイルも同じ型を使う。
// Bulletと分けているのは、追尾対象と誘導の有無という状態を持つため。
struct Missile
{
    XMFLOAT3 position = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 velocity = { 0.0f, 0.0f, 0.0f };
    // 前フレームの位置。当たり判定と煙の軌跡はこことpositionを結んだ線分で扱う
    XMFLOAT3 prevPosition = { 0.0f, 0.0f, 0.0f };

    // enemiesの添字(自機のミサイル用)。-1なら無誘導で直進する。
    // enemiesはInit()以外で要素が動かない(eraseされず、撃破はisDestroyedフラグ)ので、
    // 添字で持っても壊れない。
    int targetIndex = -1;
    // 敵のミサイル用。trueなら自機を追う。targetIndexは使わない
    bool targetsPlayer = false;
    // 回避された敵ミサイル。追尾をやめ、起爆もしない。飛んでいって寿命で消える
    bool evaded = false;

    float lifeTime = 0.0f;
    int damage = 5;
};

// 比例航法(Proportional Navigation)による誘導。
// 目標の位置と速度だけで計算するので、自機のミサイルが敵を追うときも、
// 敵のミサイルが自機を追うときも同じ式を使う。
// 視線の回転角速度に比例した横加速度をかけることで、目標の未来位置へ自然に先回りする。
inline void HomeMissile(Missile& m, const XMFLOAT3& targetPos, const XMFLOAT3& targetVel,
                        float speed, float navConstant, float maxLateralAccel, float dt)
{
    XMVECTOR pos = XMLoadFloat3(&m.position);
    XMVECTOR vel = XMLoadFloat3(&m.velocity);
    XMVECTOR toTarget = XMLoadFloat3(&targetPos) - pos;      // 視線ベクトル
    XMVECTOR relativeVel = XMLoadFloat3(&targetVel) - vel;   // 相対速度
    float distSq = XMVectorGetX(XMVector3LengthSq(toTarget));
    if (distSq < 0.0001f) return;

    XMVECTOR losRate = XMVector3Cross(toTarget, relativeVel) / distSq;
    XMVECTOR accel = XMVector3Cross(losRate, vel) * navConstant;

    // 横加速度の上限がミサイルの旋回性能そのもの。
    // 曲がりきれないと行き過ぎ、大きく回り込んでから再突入する
    float accelLen = XMVectorGetX(XMVector3Length(accel));
    if (accelLen > maxLateralAccel)
    {
        accel = accel * (maxLateralAccel / accelLen);
    }

    vel = vel + accel * dt;

    // 横加速度なので本来speedは変わらない。数値誤差で速度が育つのを防ぐ
    vel = XMVector3Normalize(vel) * speed;
    XMStoreFloat3(&m.velocity, vel);
}