#pragma once
#include <DirectXMath.h>
#include <algorithm>
using namespace DirectX;

// 最後の1機を撃墜したときのキルカメラ。時間はすべて実時間(秒)
struct KillCamParams
{
    float duration  = 2.5f;    // 全体の長さ
    float slowScale = 0.25f;   // スロー中の世界の速さ
    float slowIn    = 0.08f;   // 通常速度からスローへ落とす時間
    float slowOut   = 0.2f;    // 終わり際に通常速度へ戻す時間
    float radius    = 22.0f;   // 残骸からの距離
    float height    = 6.0f;    // 残骸からの高さ
    float sweepDeg  = 110.0f;  // 回り込む角度
    float fov       = 32.0f;   // 望遠寄りにする縦画角(度)
    float gravity   = 9.0f;    // 残骸が沈む加速
};

struct KillCamState
{
    XMFLOAT3 pos = { 0.0f, 0.0f, 0.0f };       // 残骸の位置
    XMFLOAT3 prevPos = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 vel = { 0.0f, 0.0f, 0.0f };
    XMFLOAT4 rot = { 0.0f, 0.0f, 0.0f, 1.0f }; // 撃墜時の向き
    float spin = 0.0f;                         // ロールの回転量(rad)
    float timer = 0.0f;
    float angle0 = 0.0f;                       // 回り込み開始時の水平角
    float startRadius = 0.0f;
    float startHeight = 0.0f;
};

// クリア画面。自機がまっすぐ加速して飛び去るのを、カメラが横から映す
struct ClearFlyOffParams
{
    float accel         = 90.0f;   // 加速(m/s^2)
    float maxSpeed      = 320.0f;  // 最高速度
    float sideDistance  = 28.0f;   // 機体の進路から横へ離れる距離
    float eyeHeight     = 4.0f;    // 機体からの高さ
    float lookSmooth    = 4.0f;    // 注視点が機体を追う速さ。小さいほど機体が先に画面外へ抜ける
    float blendDuration = 1.2f;    // キルカメラの位置から横位置へ寄るまでの時間
};

struct ClearFlyOffState
{
    float speed = 0.0f;
    XMFLOAT3 eyeStart = { 0.0f, 0.0f, 0.0f };   // Result突入時のカメラ位置
    XMFLOAT3 eye = { 0.0f, 0.0f, 0.0f };        // 横から映す固定位置
    XMFLOAT3 lookAt = { 0.0f, 0.0f, 0.0f };     // 追従する注視点
};

// 実時間tでの世界の速さ。入りと戻りだけ滑らかに変える
inline float KillCamTimeScale(const KillCamParams& p, float t)
{
    auto smooth = [](float x)
    {
        x = (std::max)(0.0f, (std::min)(1.0f, x));
        return x * x * (3.0f - 2.0f * x);
    };
    const float in  = smooth(t / p.slowIn);
    const float out = smooth((t - (p.duration - p.slowOut)) / p.slowOut);
    const float slow = 1.0f + (p.slowScale - 1.0f) * in;
    return slow + (1.0f - slow) * out;
}
