#include "GunEffects.h"
#include <algorithm>

using namespace DirectX;

namespace
{
    // EffectPS.hlslの形の番号
    constexpr float ShapeGlow  = 0.0f;
    constexpr float ShapeFire  = 1.0f;
    constexpr float ShapeSpark = 3.0f;

    // centerから向きdirに沿って全長lengthに伸びる板を1枚作る。
    // EffectVSは「半径size + 伸ばす長さ」を縦の半分にするので、全長の半分からsizeを引いて渡す
    Renderer::ParticleInstance MakeStreak(const XMFLOAT3& center, const XMFLOAT3& dir,
                                          float length, float size, const XMFLOAT4& color,
                                          float shape, float seed, float age)
    {
        Renderer::ParticleInstance p{};
        p.pos = center;
        p.size = size;
        p.color = color;
        p.stretchDir = dir;
        p.stretchLength = (std::max)(0.001f, length * 0.5f - size);
        p.shape = shape;
        p.seed = seed;
        p.age = age;
        p.rotation = 0.0f;
        return p;
    }

    XMFLOAT3 MoveAlong(const XMFLOAT3& p, const XMFLOAT3& dir, float t)
    {
        return { p.x + dir.x * t, p.y + dir.y * t, p.z + dir.z * t };
    }

    XMFLOAT4 Fade(const XMFLOAT4& c, float k) { return { c.x, c.y, c.z, c.w * k }; }
}

float GunEffects::Rand01()
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return (rngState & 0xFFFFFF) / 16777216.0f;
}

void GunEffects::Update(float dt, const XMFLOAT3& pos, const XMFLOAT3& dir, bool fired)
{
    // 炎は機体に付いて動くよう、位置は毎フレーム今の銃口に置き直す
    muzzlePos = pos;
    muzzleDir = dir;

    if (fired)
    {
        flashTimer = flash.life;
        flashLength = flash.length * (1.0f + (Rand01() * 2.0f - 1.0f) * flash.lengthJitter);
        flashSeed = Rand01();
    }
    else if (flashTimer > 0.0f)
    {
        flashTimer -= dt;
    }
}

void GunEffects::Draw(Renderer& renderer, const std::vector<Tracer>& tracers, bool drawFlash,
                      const XMMATRIX& view, const XMMATRIX& proj)
{
    instances.clear();

    // --- 曳光弾。オレンジの太い光の上に白い細い芯を重ねる ---
    for (const auto& t : tracers)
    {
        // 撃った直後は飛んだ距離までに縮め、筋が機体の後ろへはみ出さないようにする
        const float len = (std::min)(tracer.length, t.traveled);
        if (len < 0.01f) continue;
        const XMFLOAT3 center = MoveAlong(t.head, t.dir, -len * 0.5f);
        instances.push_back(MakeStreak(center, t.dir, len, tracer.glowWidth, tracer.glowColor, ShapeSpark, 0.0f, 0.0f));
        instances.push_back(MakeStreak(center, t.dir, len, tracer.coreWidth, tracer.coreColor, ShapeSpark, 0.0f, 0.0f));
    }

    // --- 銃口の発射炎。丸い光 + 前へ伸びる炎 + 白い芯 ---
    if (drawFlash && flashTimer > 0.0f && flash.life > 0.0f)
    {
        const float age = 1.0f - flashTimer / flash.life;   // 0=撃った瞬間 1=消える直前
        const float k = 1.0f - age;
        const XMFLOAT3 flameCenter = MoveAlong(muzzlePos, muzzleDir, flashLength * 0.5f);

        Renderer::ParticleInstance glow{};
        glow.pos = muzzlePos;
        glow.size = flash.glowSize * (1.0f - age * 0.4f);
        glow.color = Fade(flash.color, k);
        glow.shape = ShapeGlow;
        instances.push_back(glow);

        instances.push_back(MakeStreak(flameCenter, muzzleDir, flashLength, flash.width,
                                       Fade(flash.color, k), ShapeFire, flashSeed, age));
        instances.push_back(MakeStreak(MoveAlong(muzzlePos, muzzleDir, flashLength * 0.35f), muzzleDir,
                                       flashLength * 0.7f, flash.width * 0.35f,
                                       Fade(tracer.coreColor, k), ShapeSpark, 0.0f, 0.0f));
    }

    if (instances.empty()) return;
    // 全部光なので加算合成だけ
    renderer.DrawEffectParticles(instances.data(), 0, (UINT)instances.size(), view, proj);
}
