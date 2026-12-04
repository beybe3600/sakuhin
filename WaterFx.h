#pragma once
#include <vector>
#include <DirectXMath.h>
#include "Renderer.h"   // SplashParticle / SmokeParticle (Particle.h経由) と描画

// 「水」の粒: 着水の水しぶきと、ブースト中の翼端の水蒸気。
// EffectSystem(火花・爆発・煙)とは描き方(専用シェーダ)が違うので分けている。
// いつ出すかはGameSceneが決め、ここは言われた場所に出して、動かして、描くだけ
class WaterFx
{
public:
    explicit WaterFx(float seaLevel) : seaLevel(seaLevel) {}

    void Clear();   // GameScene::Init(リトライ含む)で呼ぶ。粒と翼端の前回位置を捨てる

    // ---- 水しぶき ----
    // 弾・ミサイル・自機が海面に落ちた瞬間に粒を打ち上げる。
    // scaleは発生源の大きさ。弾=1、墜落=splash.crashScale、ミサイル=splash.missileScale
    void SpawnSplash(const DirectX::XMFLOAT3& pos, float scale);
    void UpdateSplash(float dt);

    // ---- 翼端の水蒸気 ----
    // 両翼の今の位置を渡す。前フレームの位置との間に散らして、高速でも数珠つなぎにしない
    void EmitWingVapor(const DirectX::XMFLOAT3 wingPos[2],
                       const DirectX::XMFLOAT3& planeVel, const DirectX::XMFLOAT3& backwardDir);
    // ブーストを切ったとき。再開時に離れた2点を結んで長い線が出ないようにする
    void ResetWingVapor() { firstVapor = true; }
    void UpdateVapor(float dt);

    // 水蒸気 → 水しぶき の順に描く
    void Draw(Renderer& renderer, const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj);
    void DrawSplashDebugUI(const DirectX::XMFLOAT3& testPos);  // testPos: テストボタンで出す位置

    // ===== 調整値。ImGuiから触れるようpublicに置く =====
    struct SplashSettings
    {
        float gravity        = 20.0f;
        int   columnCount    = 3;       // 真上に上がる太い水柱
        float columnSpeed    = 9.0f;
        float columnSize     = 1.2f;
        int   dropletCount   = 14;      // 放射状に散る細かい飛沫
        float dropletSpeed   = 8.0f;    // 上向きの初速
        float dropletSpread  = 4.0f;    // 横向きの初速
        float dropletSize    = 0.15f;
        float dropletStretch = 0.08f;   // 速さ1あたりの引き伸ばし
        int   mistCount      = 3;       // 根元に残る薄い霧
        float mistSize       = 2.5f;
        float crashScale     = 4.0f;
        float missileScale   = 2.5f;
    };
    SplashSettings splash;

private:
    void SpawnVaporSegment(const DirectX::XMFLOAT3& fromPos, const DirectX::XMFLOAT3& toPos,
                           const DirectX::XMFLOAT3& planeVelocity, const DirectX::XMFLOAT3& backwardDir);

    float seaLevel;

    std::vector<SplashParticle> splashParticles;
    static constexpr size_t splashParticleLimit = 1024;   // 超えたら古い粒から捨てる

    std::vector<SmokeParticle> vaporParticles;
    static constexpr int vaporSpawnCount = 2;
    // 前フレームの翼端位置。水蒸気の生成をこの点と現在位置の間に散らす
    DirectX::XMFLOAT3 prevWingPos[2] = {};
    bool firstVapor = true;
};
