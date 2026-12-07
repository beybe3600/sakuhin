#pragma once
#include <vector>
#include <cstdint>
#include <DirectXMath.h>
#include "Renderer.h"

// 当たり判定の結果(HitEvent)などから呼ばれ、火花・爆発・ミサイルの煙をパーティクルで出す。
// 粒の種類ごとに構造体や描画関数を増やさず、1つの粒の型の設定値の違いで見た目を作り分ける。
// 描画はRenderer::DrawEffectParticlesのインスタンシングで、合成方法ごとに1回ずつ。
class EffectSystem
{
public:
    // EffectPS.hlslの形の番号と合わせること
    enum class Shape { Glow = 0, Fire = 1, Smoke = 2, Spark = 3 };

    void Update(float dt);
    void Draw(Renderer& renderer, const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj);
    void Clear() { particles.clear(); }

    // 弾やミサイルが敵に当たった。dirは弾の進行方向、targetVelは当たった敵の速度。
    // scaleで全体の大きさと数を変える(機銃=1、ミサイル=missileImpactScale)。withFireで小さな炎も出す
    void SpawnImpact(const DirectX::XMFLOAT3& pos, const DirectX::XMFLOAT3& dir,
                     const DirectX::XMFLOAT3& targetVel, float scale, bool withFire);

    // 敵の撃墜。閃光 → 火の玉 → 黒煙 の順に見え、火花が四方へ散る
    void SpawnExplosion(const DirectX::XMFLOAT3& pos, const DirectX::XMFLOAT3& vel, float scale);

    // ミサイルの煙。このフレームにノズルが動いた線分(from→to)に沿って煙を置き、ノズルに噴射の光を置く
    void EmitMissileTrail(const DirectX::XMFLOAT3& from, const DirectX::XMFLOAT3& to,
                          const DirectX::XMFLOAT3& missileVel);

    // 撃墜されて落ちていく機体の黒煙と炎。このフレームに機体が動いた線分(from→to)に沿って置く
    void EmitBurningTrail(const DirectX::XMFLOAT3& from, const DirectX::XMFLOAT3& to,
                          const DirectX::XMFLOAT3& planeVel);

    // 機銃の発射煙。撃つたびに銃口へ小さな煙を置く。dirは銃口の向き、planeVelは機体の速度
    void EmitGunSmoke(const DirectX::XMFLOAT3& pos, const DirectX::XMFLOAT3& dir,
                      const DirectX::XMFLOAT3& planeVel);

    int GetParticleCount() const { return (int)particles.size(); }

    // ===== 調整値。ImGuiから触れるようpublicに置く =====
    struct ImpactSettings
    {
        int   sparkCount   = 8;
        float sparkSpeed   = 22.0f;
        float sparkLife    = 0.30f;
        float sparkSize    = 0.07f;
        float sparkStretch = 0.035f;  // 速さ1あたりの引き伸ばし
        float flashSize    = 1.4f;
        float flashLife    = 0.08f;
        float smokeSize    = 0.6f;
        float smokeLife    = 0.8f;
        float inherit      = 0.9f;    // 敵の速度を何割引き継ぐか。1に近いほど火花が機体に張り付いて見える
    };
    ImpactSettings impact;
    float missileImpactScale = 2.5f;

    struct ExplosionSettings
    {
        float flashSize  = 12.0f;
        float flashLife  = 0.15f;
        int   fireCount  = 14;
        float fireSize   = 2.2f;
        float fireGrow   = 2.2f;   // 寿命の終わりに何倍になるか
        float fireLife   = 0.70f;
        float fireSpeed  = 7.0f;
        int   smokeCount = 16;
        float smokeSize  = 2.5f;
        float smokeGrow  = 3.0f;
        float smokeLife  = 2.4f;
        float smokeSpeed = 4.0f;
        float smokeDelay = 0.12f;  // 火の玉が膨らんでから煙が出るまでの遅れ
        int   sparkCount = 32;
        float sparkSpeed = 35.0f;
        float sparkLife  = 0.8f;
        float inherit    = 0.5f;   // 敵の速度を何割引き継ぐか
    };
    ExplosionSettings explosion;
    float playerExplosionScale = 0.6f;   // 自機が空中で撃墜されたときの爆発。落下が続くので小さめ
    float crashExplosionScale  = 1.5f;   // 自機が海に突っ込んだときの爆発

    struct BurnSettings
    {
        float spacing    = 0.5f;    // 煙を置く間隔(ワールド長)
        float smokeSize  = 0.8f;
        float smokeGrow  = 4.0f;
        float smokeLife  = 2.5f;
        float smokeAlpha = 0.7f;
        float fireSize   = 0.9f;
        float fireLife   = 0.25f;
    };
    BurnSettings burn;

    struct TrailSettings
    {
        float spacing   = 0.4f;    // 煙を置く間隔(ワールド長)
        float size      = 0.35f;
        float grow      = 5.0f;
        float life      = 1.6f;
        float alpha     = 0.5f;
        float spread    = 0.6f;    // 横へ広がる速さ
        float glowSize  = 0.7f;
        DirectX::XMFLOAT3 color = { 0.86f, 0.87f, 0.90f };
    };
    TrailSettings trail;

    struct GunSmokeSettings
    {
        float size    = 0.15f;
        float grow    = 4.0f;
        float life    = 0.5f;
        float alpha   = 0.35f;
        float inherit = 0.6f;   // 機体の速度を何割引き継ぐか。0だと煙がその場に置き去りになる
    };
    GunSmokeSettings gunSmoke;

    int maxParticles = 4000;   // これを超える生成は捨てる

private:
    struct Particle
    {
        DirectX::XMFLOAT3 pos = { 0.0f, 0.0f, 0.0f };
        DirectX::XMFLOAT3 vel = { 0.0f, 0.0f, 0.0f };
        float age = 0.0f;
        float life = 1.0f;
        float delay = 0.0f;       // 0になるまで動かず描かれない
        float sizeStart = 1.0f;
        float sizeEnd = 1.0f;
        DirectX::XMFLOAT4 colorStart = { 1.0f, 1.0f, 1.0f, 1.0f };
        DirectX::XMFLOAT4 colorEnd = { 1.0f, 1.0f, 1.0f, 0.0f };
        float drag = 0.0f;        // 1秒あたりの減速の強さ
        float gravity = 0.0f;     // 負なら浮き上がる
        float stretch = 0.0f;     // 速さ1あたりの引き伸ばし。0なら丸いまま
        float rotation = 0.0f;
        float spin = 0.0f;
        float fadeIn = 0.0f;      // 寿命のこの割合までかけて濃くなる
        float seed = 0.0f;
        Shape shape = Shape::Glow;
        bool  additive = true;
    };

    void Add(const Particle& p);

    float Rand01();
    float RandRange(float lo, float hi) { return lo + (hi - lo) * Rand01(); }
    DirectX::XMFLOAT3 RandUnit();   // 球面上の一様な向き

    std::vector<Particle> particles;

    // 描画のたびにヒープ確保しないよう、メンバに置いて容量を使い回す
    std::vector<Renderer::ParticleInstance> instances;
    std::vector<std::pair<float, int>> alphaOrder;
    std::vector<int> additiveOrder;

    uint32_t rngState = 0x12345678u;
};
