#pragma once
#include <d3d11.h>
#include <DirectXMath.h>
#include "Renderer.h"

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
class ExhaustCone
{
public:
    ExhaustCone() = default;
    ~ExhaustCone();

    // 生のCOMポインタを持つのでコピー禁止（二重解放の防止）
    ExhaustCone(const ExhaustCone&) = delete;
    ExhaustCone& operator=(const ExhaustCone&) = delete;

    bool Create(Renderer& renderer);

    // throttle は 0.0(通常) ～ 1.0(ブースト)
    void Update(float dt, float throttle);

    // nozzles に渡したすべてのノズル位置へ、同じメッシュを描く
    void Draw(Renderer& renderer,
              const XMFLOAT3* nozzles, int nozzleCount,
              XMVECTOR planeRotation,
              const XMMATRIX& view, const XMMATRIX& proj);

    // ---- 調整用 ----
    float radius = 0.45f;         // 円錐の半径（機体の幅6.74に対する太さ）
    float idleLength = 0.0f;      // 通常時の長さ（機体の全長5.40に対する長さ）
    float boostLength = 7.5f;     // ブースト時の長さ
    float lengthSmooth = 8.0f;    // 長さが変わる滑らかさ
    float flickerAmount = 0.08f;  // ちらつきの強さ
    float flickerSpeed = 31.0f;   // ちらつきの速さ
    float intensity = 10.0f;      // 全体の明るさ。1を超えた分がHDRのブルームでにじむ
    float fadeInLength = 1.0f;    // 長さがこれ未満のうちは暗くする。長さ0で平たい円盤が光るのを防ぐ

    XMFLOAT3 colorNear = { 0.6f, 0.8f, 1.0f };  // ノズル側（青白）
    XMFLOAT3 colorFar = { 1.0f, 0.45f, 0.1f };  // 先端側（オレンジ）

    float GetCurrentLength() const { return currentLength; }

private:
    ID3D11Buffer* vertexBuffer = nullptr;
    ID3D11Buffer* indexBuffer = nullptr;
    UINT indexCount = 0;

    float currentLength = 0.0f;
    float elapsed = 0.0f;
};
