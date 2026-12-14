#pragma once
#include<DirectXMath.h>
using namespace DirectX;

// 自機の追従カメラ。
// 注視点はレティクル(照準点)に置くので、レティクルは常に画面中央にあり、機体のほうが画面内を動く。
// カメラ自身の向きをyaw/pitchで持ち、左右・上下ともデッドゾーンで照準の向きを追う。
// 入力は照準の向き(aimDir)だけなので、マウスでもコントローラーでも同じように動く。
class Camera
{
public:
    // 描画・演出が読む現在のカメラ位置(揺れを含まない)。
    // 追従の状態はprivateのfollowEyeに分けてあるので、SetPoseで上書きされても追従は壊れない
    XMFLOAT3 position;

    // ---- 距離と高さ ----
    float distance = 8.0f;               // 自機の後ろへの基準距離
    float heightOffset = 2.3f;           // 自機より上にとる高さ。
                                         // 注視点が遠くにあるので、自機は atan(高さ/距離) だけ画面中央より下に映る
    float boostExtraDistance = 0.0f;     // ブースト中に追加で離れる距離。FOV方式に移行したため既定は0
    float boostSmoothSpeed = 8.0f;       // 距離変化の滑らかさ
    
    // 距離(前後)の追従。速度vで移動すると v ÷ この値 ぶん余分に遅れるので、
    // 加速するほど自然に離れる。速度に応じた距離の引きはここで決まる。
    float positionSmoothSpeed = 1.5f;
    // 遅れが大きいぶん、離れすぎ・近づきすぎを抑える倍率
    float minDistanceRatio = 0.6f;
    float maxDistanceRatio = 1.6f;

    // レティクルが指す距離(m)。注視点をここに置く。機銃の弾がここで画面中央に重なる
    float aimDistance = 150.0f;

    // ---- 左右:デッドゾーン ----
    // 角度で持つのは、距離や画角が変わっても画面上の広さがほぼ変わらないようにするため
    float yawDeadzone = 0.17f;       // ≒10度。この範囲では機体が画面内を左右に動く
    float yawFollowSpeed = 3.0f;     // デッドゾーンを超えた分を追う速さ
    float yawRecenterSpeed = 0.6f;   // デッドゾーン内で中央へ戻る速さ。半分戻るまで約1.2秒
    float yawMaxLag = 0.45f;         // ≒26度。これ以上は遅れない(画角からの上限と小さいほうが効く)

    // ---- 上下:デッドゾーン ----
    // 左右と同じ仕組み。この範囲では機体が画面内を上下に動き、背中・おなかが見える。
    // 機首上げ側は、自機が元々画面中央より下にいるぶん画面下端までの余裕が小さい(高さ2.3で約8度)。
    // デッドゾーンがその余裕より大きいと、上げ側は上限で頭打ちになるので、余裕より小さくしておく
    float pitchDeadzone = 0.10f;      // ≒6度
    float pitchFollowSpeed = 3.0f;    // デッドゾーンを超えた分を追う速さ
    float pitchRecenterSpeed = 0.6f;  // デッドゾーン内で中央へ戻る速さ
    float pitchMaxLag = 0.35f;        // ≒20度。遅れの上限(画角からの上限と小さいほうが効く)

    // 遅れの上限を画角から決めるときに、画面の端から内側へ残す角度(度)。
    // 機首上げでは機体が画面の下へ寄るので、これがないと画面外へ抜ける
    float screenMarginDeg = 4.0f;

    // 横の画角を求めるための縦横比。GameSceneが毎フレーム設定する
    float aspect = 16.0f / 9.0f;

    // ---- 画角(FOV) ----
    // 距離で引くのではなく、レンズを広角にしてスピード感を出す。
    // 広角ほど画面端の景色が速く流れるので、実速度以上に速く感じる。
    float fovNormal = 45.0f;       // 巡航時の縦画角(度)。従来の XM_PIDIV4 と同じ
    float fovBoost = 58.0f;        // ブースト最高速時の縦画角(度)
    float fovSmoothSpeed = 3.0f;   // 画角変化の滑らかさ。半分変わるまで約0.23秒
    float fovY = 45.0f;            // 現在の縦画角(度)。UpdateFovが毎フレーム更新する

    // ---- 最高速の段 ----
    // 速度に合わせた画角変化はゆっくりなので、最高速に届いた瞬間が分からない。
    // 届いた瞬間にもう一段だけ一気に広げ、最高速の間はその角度を保つ。
    // fovYとは別に上乗せとして持つので、速度に合わせた補間には影響しない
    float fovTopKick = 10.0f;        // 最高速の間に上乗せする画角(度)
    float fovKickInSpeed = 20.0f;    // 広げる速さ。半分まで約0.035秒で「ボッ」と広がる
    float fovKickOutSpeed = 4.0f;    // 最高速を外れたときに戻す速さ

    // ---- 後方確認 ----
    // 機体の前方上に固定で置き、機体越しに後ろを見る。
    // 注視点を機体ではなく後方に置くので、自機は画面下寄りに映り、中央に追っ手が来る。
    float lookBackDistance = 16.0f;    // 機体の前方どれだけ離れるか
    float lookBackHeight = 4.0f;       // 機体より上にとる高さ
    float lookBehindDistance = 30.0f;  // 機体の後方どこを見るか
    float rotationSmoothSpeed = 1.2f;  // 後方確認中のupの追従

    // 調整UI表示用。FollowTargetが毎フレーム更新する読み取り専用の値
    float debugCamDistance = 0.0f;    // 機体からカメラまでの距離(高さを除く)
    float debugYawLag = 0.0f;         // 照準とカメラの左右のずれ(rad)。正で照準が右
    float debugPitchLag = 0.0f;       // 照準とカメラの上下のずれ(rad)。正で照準が上(背中が見える)
    float debugYawLimit = 0.0f;       // 実際に効いている左右の上限(rad)
    float debugPitchUpLimit = 0.0f;   // 実際に効いている機首上げ側の上限(rad)
    float debugPitchDownLimit = 0.0f; // 実際に効いている機首下げ側の上限(rad)

    // aimDir: 照準の向き(Plane::GetAimDirection)。ロールを含まないので、カメラは傾かない
    void FollowTarget(const XMFLOAT3& targetPos, FXMVECTOR aimDir, float dt, bool isBoosting,
                      bool lookBack = false);

    // 等速直進を続けた後の落ち着いた状態へ一度に合わせる。
    // 開始演出で、追従カメラの行き先を作るのに使う
    void SnapToSteadyState(const XMFLOAT3& targetPos, FXMVECTOR aimDir, float speed);

    // 直前のFollowTargetが使った位置・注視点・up。演出から追従カメラへ寄せるときの移動先に使う。
    // 後方確認中は後方確認の値になる
    XMFLOAT3 GetFollowEye() const { return followEye; }
    XMFLOAT3 GetFollowLookAt() const { return followLookAt; }
    XMFLOAT3 GetFollowUp() const { return followUp; }
    void Zoom(float delta);

    // 次のFollowTargetで追従の遅れを捨て、定位置へ瞬間移動させる
    void ResetFollow() { initialized = false; }

    // speedRatio: 0=巡航以下, 1=ブースト最高速。範囲外は内部でクランプする
    // atTopSpeed: 最高速に届いている間true。最高速の段を広げる
    void UpdateFov(float speedRatio, float dt, bool atTopSpeed = false);
    // 速度に関係なく指定の画角へ寄せる。キルカメラで望遠寄りにするときに使う
    void UpdateFovTo(float targetDeg, float dt);
    // 最高速の段の上乗せ込みの画角。描画・投影は必ずここから取る
    float GetFovRadians() const { return XMConvertToRadians(fovY + fovTopKick * fovKick01); }

    // 最高速の段の今の開き具合(0..1)。ブラーなど他の演出を段に同期させるときに使う
    float GetFovKick01() const { return fovKick01; }

    // ---- カメラシェイク ----
    // 揺れはビュー空間で作り、GetViewMatrixで最後に一度だけ掛ける。
    // positionへ書き込むと追従計算に混ざり、FollowTarget内で作るとSetPoseのフェーズで途切れるため。
    // ビュー空間ならxが常に画面右・yが常に画面上なので、後方確認中も同じように揺れる。
    float shakeMax = 1.6f;          // 強さの上限。連続被弾で揺れすぎないように
    float shakeDecay = 3.2f;        // 収まる速さ。半分になるまで約0.22秒
    float shakeTranslate = 0.4f;    // 平行移動の大きさ(m)
    float shakeRotate = 0.01f;      // 回転の大きさ(rad)。平行移動だけだと画面がずれるだけで弱く見える
    float shake = 0.0f;             // 現在の強さ。調整UI表示用

    void AddShake(float amount);
    // フェーズに関係なく毎フレーム呼ぶ。被弾と同じフレームに反映するため、フェーズ更新の後に置く
    void UpdateShake(float dt);

    // 揺れ込みのビュー行列。描画・投影は必ずここから取る
    XMMATRIX GetViewMatrix() const;

    // 演出用：カメラ位置と注視点を直接指定する。追従の状態(followEyeなど)は変えない。
    // upを省略するとワールド上方向。
    void SetPose(const XMFLOAT3& eye, const XMFLOAT3& lookAt,
                 const XMFLOAT3& up = { 0.0f, 1.0f, 0.0f });

private:
    // camYaw/camPitch/followDistから位置・注視点・ビュー行列を作り、追従の出力へ書き込む
    void ApplyFollowPose(FXMVECTOR targetPos, FXMVECTOR aimDir, float dist);
    // 画角から決まる遅れの上限。機体が画面外へ出ないようにする
    void ComputeLagLimits(float dist, float& yawLimit, float& pitchUpLimit, float& pitchDownLimit) const;

    XMMATRIX viewMatrix = XMMatrixIdentity();   // 揺れを含まないビュー行列
    XMMATRIX shakeMatrix = XMMatrixIdentity();  // ビュー空間での揺れ
    float shakeTime = 0.0f;
    XMVECTOR smoothedRotation = XMQuaternionIdentity(); // 後方確認中のupに使う向き
    bool initialized = false;
    float currentBoostOffset = 0.0f;
    float fovKick01 = 0.0f;   // 最高速の段の開き具合。UpdateFov/UpdateFovToが更新する
    void UpdateFovKick(bool on, float dt);
    bool wasLookingBack = false;  // 後方確認を離した瞬間を検出する

    // ---- 追従の状態 ----
    // 外から書き換えられるpositionとは分ける。演出がSetPoseしても、追従はここから続く
    float camYaw = 0.0f;      // カメラ自身の(遅れた)水平角
    float camPitch = 0.0f;    // カメラ自身の(遅れた)仰角。上向きが正
    XMFLOAT3 followEye = { 0.0f, 0.0f, 0.0f };

    XMFLOAT3 followLookAt = { 0.0f, 0.0f, 0.0f };
    XMFLOAT3 followUp = { 0.0f, 1.0f, 0.0f };
};



