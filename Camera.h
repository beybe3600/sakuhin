#pragma once
#include<DirectXMath.h>
using namespace DirectX;

class Camera
{
public:
    XMFLOAT3 position;
    XMMATRIX viewMatrix;
    float distance = 16.0f;              // 手動ズーム(Zoom())で操作する基準距離
    float heightOffset = 3.0f;           // 機体より上にとる高さ。
                                         // FollowTargetとComputeFollowEyeの両方がこれを使う。
                                         // 片方だけ変えるとタイトルからの繋ぎが壊れるため変数化している。
    float boostExtraDistance = 0.0f;     // ブースト中に追加で離れる距離。FOV方式に移行したため既定は0
    float boostSmoothSpeed = 8.0f;       // 距離変化の滑らかさ


    // 距離方向（前後）の追従。速度vで移動すると v ÷ この値 ぶん余分に遅れるので、
    // 加速するほど自然に離れる。速度に応じた距離の引きはここで決まる。
    float positionSmoothSpeed = 1.5f;
    float rotationSmoothSpeed = 1.2f;

    // 横方向（旋回で機体の真後ろへ回り込もうとする動き）だけに効く設定。
    // デッドゾーンは角度で持つ。距離指定だと、ズームやブーストで距離が変わるたびに
    // 見かけの広さが変わってしまうため。
    float followDeadzoneAngle = 0.38f;  // これを超えた分だけ回り込む(rad) ≒ 22度
    float maxFollowAngle = 0.80f;       // 真後ろから離れてよい上限(rad) ≒ 46度
    float lateralFollowSpeed = 0.7f;    // 回り込みの速さ。小さいほど置いていかれる
    float idleFollowSpeed = 0.0f;       // デッドゾーン内での追従。0.0fで完全に静止

    // 遅れが大きいぶん、離れすぎ・近づきすぎを抑える倍率
    float minDistanceRatio = 0.6f;
    float maxDistanceRatio = 1.6f;

    // ---- 画角(FOV) ----
    // 距離で引くのではなく、レンズを広角にしてスピード感を出す。
    // 広角ほど画面端の景色が速く流れるので、実速度以上に速く感じる。
    float fovNormal = 45.0f;       // 巡航時の縦画角(度)。従来の XM_PIDIV4 と同じ
    float fovBoost = 58.0f;        // ブースト最高速時の縦画角(度)
    float fovSmoothSpeed = 3.0f;   // 画角変化の滑らかさ。半分変わるまで約0.23秒
    float fovY = 45.0f;            // 現在の縦画角(度)。UpdateFovが毎フレーム更新する

    // 調整UI表示用。FollowTargetが毎フレーム更新する読み取り専用の値
    float debugCamDistance = 0.0f;    // 機体からカメラまでの実距離
    float debugFollowAngle = 0.0f;    // 真後ろとの角度(rad)。followDeadzoneAngleと比較する

    void FollowTarget(const XMFLOAT3& targetPos, XMVECTOR targetRotation, float dt, bool isBoosting);
    void Zoom(float delta);

    // speedRatio: 0=巡航以下, 1=ブースト最高速。範囲外は内部でクランプする
    void UpdateFov(float speedRatio, float dt);
    float GetFovRadians() const { return XMConvertToRadians(fovY); }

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