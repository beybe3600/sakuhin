#pragma once
#include <DirectXMath.h>
using namespace DirectX;

// ゲーム開始の入り。自機の進路の先へカメラが先回りし、
// そこへ自機が奥から走り込んできて、カメラが追従位置へ収まる。時間はすべて実時間(秒)
struct StartIntroParams
{
    float aheadDistance = 80.0f;  // Enter時の自機から、カメラの待ち位置までの前方距離
    float sideDistance  = 10.0f;  // 進路から横へずらす量。0だと正面から突っ込んでくる絵になる
    float eyeHeight     = 3.0f;   // 待ち位置の高さ(自機から)
    float textFadeTime  = 0.3f;   // カット後にタイトル文字を消す時間
    float rushSpeed     = 110.0f; // 走り込みの初速。戻し始める地点でidleSpeedまで落ちるよう減速を逆算する
    float settleAfter   = 20.0f;  // 機体がカメラを通り過ぎてから、この距離だけ離れたら追従位置へ戻し始める
    float settleTime    = 1.0f;   // 機体の後ろから追従位置へ寄せる時間
    float maxTime       = 6.0f;   // これを過ぎたら強制的に寄せ始める(パラメータを壊したときの保険)
};

struct StartIntroState
{
    enum class Step
    {
        Rush,    // 自機が奥から走り込んでくる。カメラは待ち位置で首だけ振る
        Settle   // 通り過ぎた機体の後ろから、カメラが追従位置へ収まる
    };
    Step  step = Step::Rush;
    float timer = 0.0f;       // 今の段階に入ってからの時間
    float totalTimer = 0.0f;  // 演出全体の時間。maxTimeの判定に使う
    float speed = 0.0f;
    float decel = 0.0f;       // EnterStartIntroで残りの距離から決める
    XMFLOAT3 dir = { 0.0f, 0.0f, 1.0f };     // 進路の水平方向
    XMFLOAT3 eye = { 0.0f, 0.0f, 0.0f };     // 待ち位置
    XMFLOAT3 settleEye = { 0.0f, 0.0f, 0.0f };     // Settle開始時のカメラ位置
    // 裏で動かしている追従カメラの位置は Camera::GetFollowEye から取る。
    // 追従の状態はCameraの中でSetPoseと分けてあるので、ここへ退避する必要はない
};
