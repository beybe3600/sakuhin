#pragma once
#include <d3d11.h>
#include <DirectXMath.h>
#include "Renderer.h"
#include "ExhaustState.h"

using namespace DirectX;

// エンジンの噴射炎。
// パーティクルを毎フレーム生成するのではなく、円錐メッシュを1つだけ持ち、
// スロットルに応じて長さ（スケール）を変えて描画する。
//
// Modelクラスと同じ流儀で、自分のメッシュとテクスチャを所有し、
// Rendererの汎用入口(DrawTintedMesh)を呼ぶだけにしている。
// これによりRenderer側に炎固有の知識が増えない。
//
// メッシュは半径1・長さ1で作り、実寸はworld行列のスケールで決める。
// 円錐は -Z 方向へ伸びるので、機体の回転をそのまま掛ければ後方を向く。
//
// このクラスは「形と見た目の設定」だけを持ち、炎の今の長さなどの状態は持たない。
// 状態は機体ごとに ExhaustState として持ち、Update/Draw に渡す。
// これで1つのメッシュを何機でも使い回せる(enemyModel 1つで全敵機を描くのと同じ)
class ExhaustCone
{
public:
    ExhaustCone() = default;
    ~ExhaustCone();

    // 生のCOMポインタを持つのでコピー禁止（二重解放の防止）
    ExhaustCone(const ExhaustCone&) = delete;
    ExhaustCone& operator=(const ExhaustCone&) = delete;

    bool Create(Renderer& renderer);

    // stateを進める。throttle は 0.0(通常) ～ 1.0(ブースト)
    void Update(ExhaustState& state, float dt, float throttle) const;

    // nozzles に渡したすべてのノズル位置へ、stateの長さで同じメッシュを描く
    void Draw(Renderer& renderer, const ExhaustState& state,
              const XMFLOAT3* nozzles, int nozzleCount,
              XMVECTOR planeRotation,
              const XMMATRIX& view, const XMMATRIX& proj) const;

    // ---- 調整用 ----
    float radius = 0.32f;         // 円錐の半径（機体の幅6.74に対する太さ）
    float idleLength = 0.0f;      // 通常時の長さ（機体の全長5.40に対する長さ）
    float boostLength = 7.5f;     // ブースト時の長さ
    float lengthSmooth = 8.0f;    // 長さが変わる滑らかさ
    float startDelay = 0.25f;     // 炎が消えている状態で入力が入ってから、出始めるまでの待ち(秒)
    float spoolUpTime = 0.6f;     // 出始めてから最大になるまでの時間(秒)
    float spoolDownTime = 0.4f;   // 入力をやめてから消えるまでの時間(秒)
    float flickerAmount = 0.08f;  // ちらつきの強さ
    float flickerSpeed = 31.0f;   // ちらつきの速さ
    float intensity = 10.0f;      // 全体の明るさ。1を超えた分がHDRのブルームでにじむ
    float fadeInLength = 1.0f;    // 長さがこれ未満のうちは暗くする。長さ0で平たい円盤が光るのを防ぐ

    XMFLOAT3 colorNear = { 0.6f, 0.8f, 1.0f };  // ノズル側（青白）
    XMFLOAT3 colorFar = { 1.0f, 0.45f, 0.1f };  // 先端側（オレンジ）

    // 炎が通常時からブースト時の長さまで、どこまで伸びているか(0〜1)。
    // 疾走ブラーなど、炎と同じタイミングで出したい演出の強さに使う
    float GetBoostAmount(const ExhaustState& state) const;

private:
    ID3D11Buffer* vertexBuffer = nullptr;
    ID3D11Buffer* indexBuffer = nullptr;
    UINT indexCount = 0;
};
