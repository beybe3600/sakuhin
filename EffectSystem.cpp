#include "EffectSystem.h"
#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace
{
    XMFLOAT3 Add3(const XMFLOAT3& a, const XMFLOAT3& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
    XMFLOAT3 Scale3(const XMFLOAT3& a, float s) { return { a.x * s, a.y * s, a.z * s }; }
    float Length3(const XMFLOAT3& a) { return sqrtf(a.x * a.x + a.y * a.y + a.z * a.z); }
    XMFLOAT3 Normalize3(const XMFLOAT3& a)
    {
        float len = Length3(a);
        return (len > 1e-6f) ? Scale3(a, 1.0f / len) : XMFLOAT3{ 0.0f, 0.0f, 1.0f };
    }
    float Lerp(float a, float b, float t) { return a + (b - a) * t; }
}

// xorshift。rand()より速く、エフェクトの見た目の揺らぎには十分
float EffectSystem::Rand01()
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return (rngState & 0xFFFFFF) / 16777216.0f;
}

XMFLOAT3 EffectSystem::RandUnit()
{
    // 高さzを一様に取り、その高さの円周上で角度を取ると球面上で一様になる
    float z = RandRange(-1.0f, 1.0f);
    float a = RandRange(0.0f, XM_2PI);
    float r = sqrtf((std::max)(0.0f, 1.0f - z * z));
    return { r * cosf(a), z, r * sinf(a) };
}

void EffectSystem::Add(const Particle& p)
{
    if ((int)particles.size() >= maxParticles) return;
    particles.push_back(p);
    particles.back().seed = Rand01();
}

void EffectSystem::Update(float dt)
{
    for (auto& p : particles)
    {
        if (p.delay > 0.0f)
        {
            p.delay -= dt;
            continue;
        }

        p.age += dt;

        const float dragFactor = expf(-p.drag * dt);
        p.vel = Scale3(p.vel, dragFactor);
        p.vel.y -= p.gravity * dt;
        p.pos = Add3(p.pos, Scale3(p.vel, dt));
        p.rotation += p.spin * dt;
    }

    particles.erase(
        std::remove_if(particles.begin(), particles.end(),
            [](const Particle& p) { return p.age >= p.life; }),
        particles.end());
}

void EffectSystem::Draw(Renderer& renderer, const XMMATRIX& view, const XMMATRIX& proj)
{
    if (particles.empty()) return;

    const XMMATRIX invView = XMMatrixInverse(nullptr, view);
    XMFLOAT3 camPos;
    XMStoreFloat3(&camPos, invView.r[3]);

    // アルファ合成の粒(煙)は奥から描かないと手前の煙が奥の煙に塗られるので、距離で並べる。
    // 加算合成の粒(光・炎・火花)は順番で結果が変わらないので並べない
    alphaOrder.clear();
    additiveOrder.clear();
    for (int i = 0; i < (int)particles.size(); i++)
    {
        const Particle& p = particles[i];
        if (p.delay > 0.0f) continue;
        if (p.additive)
        {
            additiveOrder.push_back(i);
        }
        else
        {
            const float dx = p.pos.x - camPos.x, dy = p.pos.y - camPos.y, dz = p.pos.z - camPos.z;
            alphaOrder.push_back({ dx * dx + dy * dy + dz * dz, i });
        }
    }
    std::sort(alphaOrder.begin(), alphaOrder.end(),
        [](const std::pair<float, int>& a, const std::pair<float, int>& b) { return a.first > b.first; });

    auto toInstance = [](const Particle& p)
    {
        const float t = (std::min)(p.age / p.life, 1.0f);

        Renderer::ParticleInstance inst{};
        inst.pos = p.pos;
        inst.size = Lerp(p.sizeStart, p.sizeEnd, t);
        inst.color = {
            Lerp(p.colorStart.x, p.colorEnd.x, t),
            Lerp(p.colorStart.y, p.colorEnd.y, t),
            Lerp(p.colorStart.z, p.colorEnd.z, t),
            Lerp(p.colorStart.w, p.colorEnd.w, t) };
        if (p.fadeIn > 0.0f && t < p.fadeIn) inst.color.w *= t / p.fadeIn;

        const float speed = Length3(p.vel);
        if (p.stretch > 0.0f && speed > 0.01f)
        {
            inst.stretchDir = Scale3(p.vel, 1.0f / speed);
            inst.stretchLength = speed * p.stretch;
        }
        else
        {
            inst.stretchDir = { 0.0f, 0.0f, 1.0f };
            inst.stretchLength = 0.0f;
        }
        inst.shape = (float)p.shape;
        inst.seed = p.seed;
        inst.age = t;
        inst.rotation = p.rotation;
        return inst;
    };

    instances.clear();
    for (const auto& a : alphaOrder) instances.push_back(toInstance(particles[a.second]));
    for (int i : additiveOrder)      instances.push_back(toInstance(particles[i]));

    renderer.DrawEffectParticles(instances.data(),
                                 (UINT)alphaOrder.size(), (UINT)additiveOrder.size(),
                                 view, proj);
}

void EffectSystem::SpawnImpact(const XMFLOAT3& pos, const XMFLOAT3& dir,
                               const XMFLOAT3& targetVel, float scale, bool withFire)
{
    const ImpactSettings& s = impact;
    const XMFLOAT3 baseVel = Scale3(targetVel, s.inherit);
    const XMFLOAT3 back = Scale3(Normalize3(dir), -1.0f);   // 弾が来た方向へ跳ね返す

    // 閃光。一瞬だけ大きく光る
    {
        Particle p;
        p.pos = pos;
        p.vel = baseVel;
        p.life = s.flashLife;
        p.sizeStart = s.flashSize * scale;
        p.sizeEnd = s.flashSize * scale * 0.6f;
        p.colorStart = { 1.0f, 0.95f, 0.75f, 1.0f };
        p.colorEnd = { 1.0f, 0.70f, 0.30f, 0.0f };
        p.shape = Shape::Glow;
        p.additive = true;
        Add(p);
    }

    // 火花。弾が来た側の半球へ散らす
    const int sparkCount = (int)(s.sparkCount * scale + 0.5f);
    for (int i = 0; i < sparkCount; i++)
    {
        XMFLOAT3 d = Normalize3(Add3(Scale3(back, 0.8f), RandUnit()));
        Particle p;
        p.pos = pos;
        p.vel = Add3(Scale3(d, s.sparkSpeed * RandRange(0.4f, 1.0f) * sqrtf(scale)), baseVel);
        p.life = s.sparkLife * RandRange(0.6f, 1.3f);
        p.sizeStart = s.sparkSize * sqrtf(scale);
        p.sizeEnd = p.sizeStart * 0.5f;
        p.colorStart = { 1.0f, 0.90f, 0.60f, 1.0f };
        p.colorEnd = { 1.0f, 0.35f, 0.05f, 0.0f };
        p.drag = 2.0f;
        p.gravity = 9.0f;
        p.stretch = s.sparkStretch;
        p.shape = Shape::Spark;
        p.additive = true;
        Add(p);
    }

    // 着弾点に残る薄い煙
    {
        Particle p;
        p.pos = pos;
        p.vel = Add3(baseVel, Scale3(back, 1.5f));
        p.life = s.smokeLife * RandRange(0.8f, 1.2f);
        p.sizeStart = s.smokeSize * scale;
        p.sizeEnd = s.smokeSize * scale * 3.0f;
        p.colorStart = { 0.35f, 0.34f, 0.33f, 0.45f };
        p.colorEnd = { 0.45f, 0.45f, 0.45f, 0.0f };
        p.drag = 2.0f;
        p.gravity = -0.5f;
        p.fadeIn = 0.1f;
        p.rotation = RandRange(0.0f, XM_2PI);
        p.spin = RandRange(-1.0f, 1.0f);
        p.shape = Shape::Smoke;
        p.additive = false;
        Add(p);
    }

    // ミサイルは近接信管で炸裂するので、小さな炎も出す
    if (withFire)
    {
        for (int i = 0; i < 4; i++)
        {
            Particle p;
            p.pos = Add3(pos, Scale3(RandUnit(), 0.5f * scale));
            p.vel = Add3(baseVel, Scale3(RandUnit(), 3.0f * scale));
            p.life = 0.35f * RandRange(0.8f, 1.2f);
            p.sizeStart = 0.8f * scale;
            p.sizeEnd = 1.6f * scale;
            p.colorStart = { 1.0f, 0.80f, 0.40f, 1.0f };
            p.colorEnd = { 0.60f, 0.10f, 0.02f, 0.0f };
            p.drag = 3.0f;
            p.rotation = RandRange(0.0f, XM_2PI);
            p.spin = RandRange(-2.0f, 2.0f);
            p.shape = Shape::Fire;
            p.additive = true;
            Add(p);
        }
    }
}

void EffectSystem::SpawnExplosion(const XMFLOAT3& pos, const XMFLOAT3& vel, float scale)
{
    const ExplosionSettings& s = explosion;
    const XMFLOAT3 baseVel = Scale3(vel, s.inherit);

    // 閃光
    {
        Particle p;
        p.pos = pos;
        p.vel = baseVel;
        p.life = s.flashLife;
        p.sizeStart = s.flashSize * scale;
        p.sizeEnd = s.flashSize * scale * 1.3f;
        p.colorStart = { 1.0f, 0.95f, 0.80f, 1.0f };
        p.colorEnd = { 1.0f, 0.60f, 0.30f, 0.0f };
        p.shape = Shape::Glow;
        p.additive = true;
        Add(p);
    }

    // 火の玉。中心付近にばらけて置き、膨らみながら白→橙→暗い赤へ
    for (int i = 0; i < s.fireCount; i++)
    {
        Particle p;
        p.pos = Add3(pos, Scale3(RandUnit(), RandRange(0.0f, 1.2f) * scale));
        p.vel = Add3(baseVel, Scale3(RandUnit(), s.fireSpeed * RandRange(0.3f, 1.0f) * scale));
        p.life = s.fireLife * RandRange(0.7f, 1.3f);
        p.sizeStart = s.fireSize * RandRange(0.7f, 1.2f) * scale;
        p.sizeEnd = p.sizeStart * s.fireGrow;
        p.colorStart = { 1.0f, 0.85f, 0.45f, 1.0f };
        p.colorEnd = { 0.55f, 0.08f, 0.02f, 0.0f };
        p.drag = 2.5f;
        p.gravity = -1.0f;
        p.rotation = RandRange(0.0f, XM_2PI);
        p.spin = RandRange(-1.5f, 1.5f);
        p.shape = Shape::Fire;
        p.additive = true;
        Add(p);
    }

    // 黒煙。火の玉が膨らんだ後に出て、ゆっくり広がりながら昇る
    for (int i = 0; i < s.smokeCount; i++)
    {
        Particle p;
        p.pos = Add3(pos, Scale3(RandUnit(), RandRange(0.0f, 1.5f) * scale));
        p.vel = Add3(Scale3(baseVel, 0.6f), Scale3(RandUnit(), s.smokeSpeed * RandRange(0.3f, 1.0f) * scale));
        p.vel.y += 1.5f;
        p.delay = s.smokeDelay * RandRange(0.5f, 1.5f);
        p.life = s.smokeLife * RandRange(0.75f, 1.25f);
        p.sizeStart = s.smokeSize * RandRange(0.8f, 1.2f) * scale;
        p.sizeEnd = p.sizeStart * s.smokeGrow;
        p.colorStart = { 0.10f, 0.09f, 0.085f, 0.75f };
        p.colorEnd = { 0.25f, 0.24f, 0.24f, 0.0f };
        p.drag = 1.2f;
        p.gravity = -0.6f;
        p.fadeIn = 0.1f;
        p.rotation = RandRange(0.0f, XM_2PI);
        p.spin = RandRange(-0.6f, 0.6f);
        p.shape = Shape::Smoke;
        p.additive = false;
        Add(p);
    }

    // 火花。四方へ飛び、重力で弧を描いて落ちる
    for (int i = 0; i < s.sparkCount; i++)
    {
        Particle p;
        p.pos = pos;
        p.vel = Add3(baseVel, Scale3(RandUnit(), s.sparkSpeed * RandRange(0.4f, 1.0f) * scale));
        p.life = s.sparkLife * RandRange(0.5f, 1.2f);
        p.sizeStart = 0.1f * scale;
        p.sizeEnd = 0.05f * scale;
        p.colorStart = { 1.0f, 0.90f, 0.60f, 1.0f };
        p.colorEnd = { 1.0f, 0.35f, 0.05f, 0.0f };
        p.drag = 1.5f;
        p.gravity = 12.0f;
        p.stretch = 0.03f;
        p.shape = Shape::Spark;
        p.additive = true;
        Add(p);
    }
}

void EffectSystem::EmitMissileTrail(const XMFLOAT3& from, const XMFLOAT3& to, const XMFLOAT3& missileVel)
{
    const TrailSettings& s = trail;
    const XMFLOAT3 seg = { to.x - from.x, to.y - from.y, to.z - from.z };
    const float len = Length3(seg);
    const XMFLOAT3 dir = Normalize3(missileVel);

    // 線分に沿って等間隔に置く。フレームレートが変わっても煙の密度が変わらない
    int count = (s.spacing > 0.01f) ? (int)ceilf(len / s.spacing) : 0;
    if (count > 32) count = 32;
    for (int i = 0; i < count; i++)
    {
        const float t = (i + Rand01()) / count;
        Particle p;
        p.pos = { from.x + seg.x * t, from.y + seg.y * t, from.z + seg.z * t };
        p.vel = Add3(Scale3(RandUnit(), s.spread), Scale3(dir, -1.5f));
        p.life = s.life * RandRange(0.8f, 1.2f);
        p.sizeStart = s.size;
        p.sizeEnd = s.size * s.grow;
        p.colorStart = { s.color.x, s.color.y, s.color.z, s.alpha };
        p.colorEnd = { s.color.x * 0.9f, s.color.y * 0.9f, s.color.z * 0.9f, 0.0f };
        p.drag = 1.0f;
        p.gravity = -0.3f;
        p.fadeIn = 0.05f;
        p.rotation = RandRange(0.0f, XM_2PI);
        p.spin = RandRange(-0.8f, 0.8f);
        p.shape = Shape::Smoke;
        p.additive = false;
        Add(p);
    }

    // ノズルの噴射光。毎フレーム寿命の短い光を置き直すことで、ミサイルに付いて見える
    {
        Particle p;
        p.pos = to;
        p.vel = missileVel;
        p.life = 0.05f;
        p.sizeStart = s.glowSize;
        p.sizeEnd = s.glowSize * 0.7f;
        p.colorStart = { 1.0f, 0.85f, 0.55f, 1.0f };
        p.colorEnd = { 1.0f, 0.45f, 0.15f, 0.3f };
        p.shape = Shape::Glow;
        p.additive = true;
        Add(p);
    }
}

void EffectSystem::EmitGunSmoke(const XMFLOAT3& pos, const XMFLOAT3& dir, const XMFLOAT3& planeVel)
{
    const GunSmokeSettings& s = gunSmoke;
    Particle p;
    p.pos = pos;
    p.vel = Add3(Add3(Scale3(planeVel, s.inherit), Scale3(dir, 4.0f)), Scale3(RandUnit(), 0.8f));
    p.life = s.life * RandRange(0.8f, 1.2f);
    p.sizeStart = s.size;
    p.sizeEnd = s.size * s.grow;
    p.colorStart = { 0.80f, 0.80f, 0.82f, s.alpha };
    p.colorEnd = { 0.70f, 0.70f, 0.72f, 0.0f };
    p.drag = 3.0f;
    p.gravity = -0.2f;
    p.fadeIn = 0.05f;
    p.rotation = RandRange(0.0f, XM_2PI);
    p.spin = RandRange(-1.0f, 1.0f);
    p.shape = Shape::Smoke;
    p.additive = false;
    Add(p);
}

void EffectSystem::EmitBurningTrail(const XMFLOAT3& from, const XMFLOAT3& to, const XMFLOAT3& planeVel)
{
    const BurnSettings& s = burn;
    const XMFLOAT3 seg = { to.x - from.x, to.y - from.y, to.z - from.z };
    const float len = Length3(seg);

    // ミサイルの煙と同じく線分に沿って等間隔に置く。落下が速くなっても煙が途切れない
    int count = (s.spacing > 0.01f) ? (int)ceilf(len / s.spacing) : 0;
    if (count > 32) count = 32;
    for (int i = 0; i < count; i++)
    {
        const float t = (i + Rand01()) / count;
        const XMFLOAT3 pos = { from.x + seg.x * t, from.y + seg.y * t, from.z + seg.z * t };

        // 黒煙。機体の速度は引き継がず、その場に残して尾を引かせる
        {
            Particle p;
            p.pos = pos;
            p.vel = Scale3(RandUnit(), 0.8f);
            p.life = s.smokeLife * RandRange(0.8f, 1.2f);
            p.sizeStart = s.smokeSize * RandRange(0.8f, 1.2f);
            p.sizeEnd = p.sizeStart * s.smokeGrow;
            p.colorStart = { 0.10f, 0.09f, 0.085f, s.smokeAlpha };
            p.colorEnd = { 0.25f, 0.24f, 0.24f, 0.0f };
            p.drag = 1.0f;
            p.gravity = -0.6f;
            p.fadeIn = 0.05f;
            p.rotation = RandRange(0.0f, XM_2PI);
            p.spin = RandRange(-0.6f, 0.6f);
            p.shape = Shape::Smoke;
            p.additive = false;
            Add(p);
        }

        // 炎。寿命を短くして、機体のすぐ後ろだけが燃えて見えるようにする
        {
            Particle p;
            p.pos = pos;
            p.vel = Add3(Scale3(planeVel, 0.3f), Scale3(RandUnit(), 1.0f));
            p.life = s.fireLife * RandRange(0.7f, 1.3f);
            p.sizeStart = s.fireSize * RandRange(0.7f, 1.2f);
            p.sizeEnd = p.sizeStart * 1.8f;
            p.colorStart = { 1.0f, 0.75f, 0.35f, 1.0f };
            p.colorEnd = { 0.55f, 0.08f, 0.02f, 0.0f };
            p.drag = 2.0f;
            p.rotation = RandRange(0.0f, XM_2PI);
            p.spin = RandRange(-1.5f, 1.5f);
            p.shape = Shape::Fire;
            p.additive = true;
            Add(p);
        }
    }
}
