#include "WaterFx.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "imgui.h"

using namespace DirectX;

void WaterFx::Clear()
{
    splashParticles.clear();
    vaporParticles.clear();
    firstVapor = true;
}

// ===== 水しぶき =====

void WaterFx::SpawnSplash(const XMFLOAT3& pos, float scale)
{
    auto rnd = [](float lo, float hi) { return lo + (hi - lo) * (rand() / (float)RAND_MAX); };

    // 弾は海面を少し越えてから検出されるので、発生位置を海面に揃える
    const XMFLOAT3 base = { pos.x, seaLevel, pos.z };

    // 大きい発生源ほど高く上がるが、比例させると墜落の水柱が高すぎるので平方根で抑える
    const float speedScale = sqrtf(scale);

    auto push = [&](SplashParticle::Kind kind, const XMFLOAT3& vel,
                    float size, float life, float drag)
    {
        SplashParticle p;
        p.kind = kind;
        p.pos = base;
        p.vel = vel;
        p.size = size;
        p.life = p.maxLife = life;
        p.drag = drag;
        splashParticles.push_back(p);
    };

    // 水柱。ほぼ真上へ、わずかに横へぶれる
    for (int i = 0; i < splash.columnCount; i++)
    {
        push(SplashParticle::Kind::Column,
             { rnd(-0.5f, 0.5f), splash.columnSpeed * speedScale * rnd(0.7f, 1.1f), rnd(-0.5f, 0.5f) },
             splash.columnSize * scale * rnd(0.8f, 1.2f), rnd(0.5f, 0.8f), 1.5f);
    }

    // 飛沫。全方位へ散り、放物線を描いて落ちる
    for (int i = 0; i < splash.dropletCount; i++)
    {
        const float a = rnd(0.0f, XM_2PI);
        const float h = splash.dropletSpread * speedScale * rnd(0.3f, 1.0f);
        push(SplashParticle::Kind::Droplet,
             { cosf(a) * h, splash.dropletSpeed * speedScale * rnd(0.5f, 1.2f), sinf(a) * h },
             splash.dropletSize * scale * rnd(0.7f, 1.3f), rnd(0.8f, 1.4f), 0.3f);
    }

    // 霧。根元でゆっくり広がって消える
    for (int i = 0; i < splash.mistCount; i++)
    {
        const float a = rnd(0.0f, XM_2PI);
        push(SplashParticle::Kind::Mist,
             { cosf(a) * 1.5f * speedScale, 1.0f * speedScale, sinf(a) * 1.5f * speedScale },
             splash.mistSize * scale * rnd(0.8f, 1.2f), rnd(1.0f, 1.6f), 3.0f);
    }

    // 上限を超えたぶんは古い粒(先頭)から捨てる
    if (splashParticles.size() > splashParticleLimit)
    {
        const size_t over = splashParticles.size() - splashParticleLimit;
        splashParticles.erase(splashParticles.begin(), splashParticles.begin() + over);
    }
}

void WaterFx::UpdateSplash(float dt)
{
    for (auto& p : splashParticles)
    {
        // 霧は空気に浮くので重力をほとんど受けない
        const float g = (p.kind == SplashParticle::Kind::Mist) ? splash.gravity * 0.05f : splash.gravity;
        p.vel.y -= g * dt;

        // 指数減衰の近似。dtが大きくても符号が反転しない形にしてある
        const float k = 1.0f / (1.0f + p.drag * dt);
        p.vel.x *= k;
        p.vel.y *= k;
        p.vel.z *= k;

        p.pos.x += p.vel.x * dt;
        p.pos.y += p.vel.y * dt;
        p.pos.z += p.vel.z * dt;

        p.life -= dt;
    }

    // 寿命切れか、落ちてきて海に戻った粒を消す
    const float sea = seaLevel;
    splashParticles.erase(
        std::remove_if(splashParticles.begin(), splashParticles.end(),
            [sea](const SplashParticle& p) {
                return p.life <= 0.0f || (p.pos.y < sea && p.vel.y < 0.0f);
            }),
        splashParticles.end());
}

// ===== 翼端の水蒸気 =====

void WaterFx::EmitWingVapor(const XMFLOAT3 wingPos[2],
                            const XMFLOAT3& planeVel, const XMFLOAT3& backwardDir)
{
    // 初回は前フレーム位置が無いので、今の位置で埋めて補間を無効化する
    if (firstVapor)
    {
        for (int i = 0; i < 2; i++) prevWingPos[i] = wingPos[i];
        firstVapor = false;
    }

    for (int i = 0; i < 2; i++)
    {
        SpawnVaporSegment(prevWingPos[i], wingPos[i], planeVel, backwardDir);
    }

    for (int i = 0; i < 2; i++) prevWingPos[i] = wingPos[i];
}

void WaterFx::SpawnVaporSegment(const XMFLOAT3& fromPos, const XMFLOAT3& toPos,
                                const XMFLOAT3& planeVelocity, const XMFLOAT3& backwardDir)
{
    // 細く・薄く・少なめに。後方へ真っ直ぐ流れる線状の蒸気にする
    for (int i = 0; i < vaporSpawnCount; i++)
    {
        SmokeParticle p;

        // 線状に見せたいので、区間への分散が特に効く
        float u = (vaporSpawnCount > 1) ? (float)i / (float)(vaporSpawnCount - 1) : 1.0f;
        p.pos = {
            fromPos.x + (toPos.x - fromPos.x) * u,
            fromPos.y + (toPos.y - fromPos.y) * u,
            fromPos.z + (toPos.z - fromPos.z) * u
        };

        const float exhaustSpeed = 2.0f; // 後方へ流す速さ。速めにして線状に見せる
        p.vel = {
            planeVelocity.x * 0.5f + backwardDir.x * exhaustSpeed + (rand() % 100 - 50) * 0.003f,
            planeVelocity.y * 0.5f + backwardDir.y * exhaustSpeed + (rand() % 100 - 50) * 0.003f,
            planeVelocity.z * 0.5f + backwardDir.z * exhaustSpeed
        };

        p.life = p.maxLife = 0.4f; // 短命(長く尾を引きすぎないように)
        p.size = 0.06f;            // 非常に小さい
        vaporParticles.push_back(p);
    }
}

void WaterFx::UpdateVapor(float dt)
{
    for (auto& p : vaporParticles)
    {
        p.pos.x += p.vel.x * dt;
        p.pos.y += p.vel.y * dt;
        p.pos.z += p.vel.z * dt;

        p.life -= dt;
    }

    vaporParticles.erase(
        std::remove_if(vaporParticles.begin(), vaporParticles.end(),
            [](const SmokeParticle& p) { return p.life <= 0; }),
        vaporParticles.end()
    );
}

// ===== 描画 =====

void WaterFx::Draw(Renderer& renderer, const XMMATRIX& view, const XMMATRIX& proj)
{
    renderer.DrawVaporParticles(vaporParticles, view, proj);
    renderer.DrawSplashParticles(splashParticles, seaLevel, splash.dropletStretch, view, proj);
}

void WaterFx::DrawSplashDebugUI(const XMFLOAT3& testPos)
{
    ImGui::Text(u8"粒の数: %d / %d", (int)splashParticles.size(), (int)splashParticleLimit);

    ImGui::DragFloat(u8"重力", &splash.gravity, 0.5f, 0.0f, 100.0f);

    ImGui::SeparatorText(u8"水柱");
    ImGui::DragInt(u8"数##column", &splash.columnCount, 0.1f, 0, 20);
    ImGui::DragFloat(u8"初速##column", &splash.columnSpeed, 0.1f, 0.0f, 50.0f);
    ImGui::DragFloat(u8"大きさ##column", &splash.columnSize, 0.02f, 0.0f, 10.0f);

    ImGui::SeparatorText(u8"飛沫");
    ImGui::DragInt(u8"数##droplet", &splash.dropletCount, 0.2f, 0, 100);
    ImGui::DragFloat(u8"上向きの初速", &splash.dropletSpeed, 0.1f, 0.0f, 50.0f);
    ImGui::DragFloat(u8"横向きの初速", &splash.dropletSpread, 0.1f, 0.0f, 50.0f);
    ImGui::DragFloat(u8"大きさ##droplet", &splash.dropletSize, 0.005f, 0.0f, 2.0f);
    ImGui::DragFloat(u8"引き伸ばし", &splash.dropletStretch, 0.002f, 0.0f, 1.0f, "%.3f");
    ImGui::SetItemTooltip(u8"速さ1あたりに縦へ伸ばす割合。0で丸い粒のまま");

    ImGui::SeparatorText(u8"霧");
    ImGui::DragInt(u8"数##mist", &splash.mistCount, 0.1f, 0, 20);
    ImGui::DragFloat(u8"大きさ##mist", &splash.mistSize, 0.05f, 0.0f, 20.0f);

    ImGui::SeparatorText(u8"発生源ごとの倍率");
    ImGui::DragFloat(u8"墜落", &splash.crashScale, 0.05f, 0.1f, 10.0f);
    ImGui::DragFloat(u8"ミサイル", &splash.missileScale, 0.05f, 0.1f, 10.0f);

    ImGui::SeparatorText(u8"テスト");
    if (ImGui::Button(u8"弾"))       SpawnSplash(testPos, 1.0f);
    ImGui::SameLine();
    if (ImGui::Button(u8"墜落"))     SpawnSplash(testPos, splash.crashScale);
    ImGui::SameLine();
    if (ImGui::Button(u8"ミサイル")) SpawnSplash(testPos, splash.missileScale);
    ImGui::SetItemTooltip(u8"自機の前方40の海面にしぶきを出す");
}
