#pragma once
#include <vector>
#include <cstdint>
#include <DirectXMath.h>
#include "Renderer.h"

// 機銃の見た目。銃口の発射炎と、光る弾の筋(曳光弾)を描く。
// 自機や弾(Bullet)の型は知らない。GameSceneから位置と向きの数値だけを受け取る。
// 描画はEffectSystemと同じRenderer::DrawEffectParticlesを使い、専用のシェーダーは持たない。
class GunEffects
{
public:
    // 曳光弾1本分。headは弾の今の位置、dirは進む向き(正規化済み)、traveledは銃口から飛んだ距離
    struct Tracer
    {
        DirectX::XMFLOAT3 head;
        DirectX::XMFLOAT3 dir;
        float traveled;
    };

    // 毎フレーム呼ぶ。muzzlePos/muzzleDirは今の銃口。firedがtrueなら発射炎を出し直す
    void Update(float dt, const DirectX::XMFLOAT3& muzzlePos,
                const DirectX::XMFLOAT3& muzzleDir, bool fired);
    void Clear() { flashTimer = 0.0f; }

    // drawFlashがfalseなら発射炎は描かない(機体を描かない場面用)
    void Draw(Renderer& renderer, const std::vector<Tracer>& tracers, bool drawFlash,
              const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj);

    // ===== 調整値。ImGuiから触れるようpublicに置く =====
    struct TracerSettings
    {
        float length    = 4.0f;    // 光の筋の長さ(ワールド長)。銃口のそばでは飛んだ距離までに縮める
        float coreWidth = 0.05f;   // 白い芯の太さ(半径)
        float glowWidth = 0.16f;   // まわりのオレンジの太さ(半径)
        DirectX::XMFLOAT4 coreColor = { 1.0f, 0.95f, 0.80f, 1.0f };
        DirectX::XMFLOAT4 glowColor = { 1.0f, 0.50f, 0.12f, 0.7f };
    };
    TracerSettings tracer;

    struct FlashSettings
    {
        float life         = 0.05f;  // 1発の炎が見えている秒数
        float length       = 1.4f;   // 前へ伸びる炎の長さ
        float lengthJitter = 0.35f;  // 撃つたびに長さを何割揺らすか
        float width        = 0.18f;  // 炎の太さ(半径)
        float glowSize     = 0.45f;  // 銃口の丸い光の半径
        DirectX::XMFLOAT4 color = { 1.0f, 0.55f, 0.15f, 1.0f };
    };
    FlashSettings flash;

private:
    float Rand01();

    DirectX::XMFLOAT3 muzzlePos = { 0.0f, 0.0f, 0.0f };
    DirectX::XMFLOAT3 muzzleDir = { 0.0f, 0.0f, 1.0f };
    float flashTimer = 0.0f;
    float flashLength = 0.0f;
    float flashSeed = 0.0f;

    std::vector<Renderer::ParticleInstance> instances;   // 毎フレームの確保を避けて使い回す
    uint32_t rngState = 0x9E3779B9u;
};
