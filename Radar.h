#pragma once
#include <DirectXMath.h>
#include <vector>

using namespace DirectX;

// レーダーに映す1個ぶんの情報。
// Enemyをそのまま渡すとHUDがAIの内部状態(EnemyState)に引きずられるので、
// 「表示に必要な事実」だけに削いでから渡す。
// 敵以外(僚機・目標地点など)を映したくなってもRadar側を触らずに済む。
struct RadarBlip
{
    XMFLOAT3 position = { 0.0f, 0.0f, 0.0f };
    bool isThreat = false;   // 強調表示するか。誰が脅威かの判断は呼び出し側の責任
};

// 自機の前方を常に画面の上に向けた、XZ平面の見下ろしレーダー。
// 探知距離の内側にいる相手は円内に位置を、外側にいる相手は円周上に方向だけを描く。
//
// GPUリソースを持たないのでCreate()も後始末も要らず、値として持てばよい。
// 描画はImGuiのDrawListに載せるだけなのでRendererには一切手を入れていない。
// ImGuiへの依存は.cppに閉じ込めてある(GameScene::DrawOverlayTextと同じ流儀)。
class Radar
{
public:
    // ---- 調整用 ----
    float radius = 90.0f;        // 画面上の半径(px)
    float margin = 24.0f;        // 画面の右下端からの余白(px)
    float range = 250.0f;        // 探知距離(ワールド単位)。超えると円周の矢印になる
    float altThreshold = 8.0f;   // この高度差を超えたら色と目印を上下に振り分ける
    float blipSize = 3.5f;       // 範囲内に描く点の半径(px)
    float arrowSize = 5.0f;      // 範囲外に描く矢印の大きさ(px)

    // selfRotは自機の姿勢クォータニオン。ここからXZ平面のヨー角だけを取り出す
    void Draw(const XMFLOAT3& selfPos, XMVECTOR selfRot,
              const std::vector<RadarBlip>& blips) const;
};
