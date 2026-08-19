#include "GameScene.h"
#include <stdio.h>
#include "imgui.h"
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
const XMFLOAT3 GameScene::engineOffsets[3] = {
    { 0.0f,   -0.15f, -2.625f },
    { 0.825f, -0.35f, -2.625f },
    {-0.825f, -0.35f, -2.625f },
};

const XMFLOAT3 GameScene::gunOffsets[2] = {
    { 0.75f, -0.05f, -0.8f },
    {-0.75f, -0.05f, -0.8f },
};
const XMFLOAT3 GameScene::wingVaporOffsets[2] = {
    { 1.4f, -0.05f, -0.3f },
    {-1.4f, -0.05f, -0.3f },
};
void GameScene::Init()
{
    firstPlaneUpdate = true;
    prevPlanePos = { 0.0f, 0.0f, 0.0f };
    flameParticles.clear();
    smokeParticles.clear();
    enemies.clear();

    if (playerModel.LoadFromFile(renderer, "Assets/StarSparrow/StarSparrow01.obj"))
    {
        playerModel.LoadTexture(renderer, L"Assets/StarSparrow/Textures/StarSparrow_Blue.png");
    }
    else
    {
        OutputDebugStringA("戦闘機モデルの読み込みに失敗しました\n");
    }

    if (enemyModel.LoadFromFile(renderer, "Assets/StarSparrow/StarSparrow01.obj"))
    {
        enemyModel.LoadTexture(renderer, L"Assets/StarSparrow/Textures/StarSparrow_Red.png");
    }
    else
    {
        OutputDebugStringA("敵機モデルの読み込みに失敗しました\n");
    }

    Enemy e1;
    e1.position = { -10.0f, 10.0f, 40.0f };
    e1.patrolCenter = { -10.0f, 10.0f, 60.0f };
    e1.patrolRadiusXZ = 90.0f;
    e1.patrolRadiusY = 25.0f;
    e1.speed = 14.0f;
    enemies.push_back(e1);

    Enemy e2;
    e2.position = { 20.0f, 15.0f, 30.0f };
    e2.patrolCenter = { 20.0f, 15.0f, 90.0f };
    e2.patrolRadiusXZ = 90.0f;
    e2.patrolRadiusY = 25.0f;
    e2.speed = 14.0f;
    enemies.push_back(e2);

    // ★空・海・炎テクスチャはWinMain側でRenderer初期化直後に1回だけ読み込むので、ここでは何もしない
}

void GameScene::SpawnFlameParticles(const XMFLOAT3& enginePos, const XMFLOAT3& planeVelocity, const XMFLOAT3& backwardDir)
{
    for (int i = 0; i < 60; i++)
    {
        FlameParticle p;
        p.pos = enginePos;

        const float exhaustSpeed = 3.0f;
        p.vel = {
            planeVelocity.x + backwardDir.x * exhaustSpeed + (rand() % 100 - 50) * 0.001f,
            planeVelocity.y + backwardDir.y * exhaustSpeed + (rand() % 100 - 50) * 0.001f,
            planeVelocity.z + backwardDir.z * exhaustSpeed
        };

        p.life = p.maxLife = 0.3f;
        p.size = 3.8f;
        flameParticles.push_back(p);
    }
}

void GameScene::DrawDebugUI()
{
    ImGui::Begin(u8"敵の動き調整");

    for (size_t i = 0; i < enemies.size(); i++)
    {
        auto& e = enemies[i];
        ImGui::PushID((int)i);

        if (ImGui::CollapsingHeader((std::string(u8"Enemy ") + std::to_string(i)).c_str(),
            ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::DragFloat3(u8"巡回中心 (patrolCenter)", &e.patrolCenter.x, 0.5f);
            ImGui::DragFloat(u8"水平巡回半径 (XZ)", &e.patrolRadiusXZ, 0.5f, 0.0f, 300.0f);
            ImGui::DragFloat(u8"垂直巡回半径 (Y)", &e.patrolRadiusY, 0.5f, 0.0f, 300.0f);
            ImGui::DragFloat(u8"速度 (speed)", &e.speed, 0.5f, 0.0f, 100.0f);

            ImGui::Text(u8"現在位置: (%.1f, %.1f, %.1f)",
                e.position.x, e.position.y, e.position.z);
            ImGui::Checkbox(u8"撃破済み", &e.isDestroyed);
        }

        ImGui::PopID();
    }

    ImGui::End();
}

void GameScene::UpdateSmokeParticles(float dt)
{
    for (auto& p : smokeParticles)
    {
        p.pos.x += p.vel.x * dt;
        p.pos.y += p.vel.y * dt;
        p.pos.z += p.vel.z * dt;

        p.life -= dt;
    }

    smokeParticles.erase(
        std::remove_if(smokeParticles.begin(), smokeParticles.end(),
            [](const SmokeParticle& p) { return p.life <= 0; }),
        smokeParticles.end()
    );
}

void GameScene::SpawnSmokeParticles(const XMFLOAT3& enginePos, const XMFLOAT3& planeVelocity, const XMFLOAT3& backwardDir)
{
    // 炎より少ない数・遅い速度・長い寿命でふわっと広がる煙にする
    for (int i = 0; i < 3; i++)
    {
        SmokeParticle p;
        p.pos = enginePos;

        const float exhaustSpeed = 0.8f; // 炎より遅め
        p.vel = {
            planeVelocity.x * 0.3f + backwardDir.x * exhaustSpeed + (rand() % 100 - 50) * 0.01f,
            planeVelocity.y * 0.3f + backwardDir.y * exhaustSpeed + (rand() % 100 - 50) * 0.01f + 0.3f, // わずかに上昇
            planeVelocity.z * 0.3f + backwardDir.z * exhaustSpeed
        };

        p.life = p.maxLife = 0.8f; // 炎(0.3f)より長く残す
        p.size = 0.35f;
        smokeParticles.push_back(p);
    }
}
void GameScene::SpawnWingVapor(const XMFLOAT3& wingPos, const XMFLOAT3& planeVelocity, const XMFLOAT3& backwardDir)
{
    // エンジン煙より細く・薄く・少なめに。後方へ真っ直ぐ流れる線状の蒸気にする
    for (int i = 0; i < 2; i++)
    {
        SmokeParticle p;
        p.pos = wingPos;

        const float exhaustSpeed = 2.0f; // エンジン煙より速く後方へ流す(線状に見せるため)
        p.vel = {
            planeVelocity.x * 0.5f + backwardDir.x * exhaustSpeed + (rand() % 100 - 50) * 0.003f,
            planeVelocity.y * 0.5f + backwardDir.y * exhaustSpeed + (rand() % 100 - 50) * 0.003f,
            planeVelocity.z * 0.5f + backwardDir.z * exhaustSpeed
        };

        p.life = p.maxLife = 0.4f; // 短命(長く尾を引きすぎないように)
        p.size = 0.06f;            // 非常に小さい
        smokeParticles.push_back(p);
    }
}

void GameScene::UpdateFlameParticles(float dt)
{
    for (auto& p : flameParticles)
    {
        p.pos.x += p.vel.x * dt;
        p.pos.y += p.vel.y * dt;
        p.pos.z += p.vel.z * dt;

        p.life -= dt;

        float t = 1.0f - (p.life / p.maxLife);
        p.color.x = 1.0f - t;
        p.color.y = 0.8f - t;
        p.color.z = 0.2f + t;
    }

    flameParticles.erase(
        std::remove_if(flameParticles.begin(), flameParticles.end(),
            [](const FlameParticle& p) { return p.life <= 0; }),
        flameParticles.end()
    );
}

bool GameScene::CheckClearCondition() const
{
    for (const auto& e : enemies)
    {
        if (!e.isDestroyed) return false;
    }
    return true;
}

void GameScene::Update(float dt)
{
    plane.Update(dt);
    camera.FollowTarget(plane.GetPosition(), plane.GetCameraRotation(), dt, plane.IsBoosting());

    bool firing = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    XMVECTOR forwardV = plane.GetAimDirection();

    XMFLOAT3 planePos = plane.GetPosition();
    XMVECTOR planePosV = XMLoadFloat3(&planePos);

    std::vector<XMFLOAT3> gunWorldPositions;
    for (int i = 0; i < 2; i++)
    {
        XMVECTOR localOffset = XMVectorSet(
            gunOffsets[i].x, gunOffsets[i].y, gunOffsets[i].z, 0.0f);
        XMVECTOR worldOffset = XMVector3Rotate(localOffset, plane.GetRotation());
        XMVECTOR gunPosV = planePosV + worldOffset;

        XMFLOAT3 gunPos;
        XMStoreFloat3(&gunPos, gunPosV);
        gunWorldPositions.push_back(gunPos);
    }

    weapon.Update(dt, firing, gunWorldPositions, forwardV, enemies);

    XMFLOAT3 currentEnginePos[3];
    for (int i = 0; i < 3; i++)
    {
        XMVECTOR localOffset = XMVectorSet(
            engineOffsets[i].x, engineOffsets[i].y, engineOffsets[i].z, 0.0f);
        XMVECTOR worldOffset = XMVector3Rotate(localOffset, plane.GetRotation());
        XMVECTOR enginePosV = planePosV + worldOffset;
        XMStoreFloat3(&currentEnginePos[i], enginePosV);
    }

    XMFLOAT3 planeVel = { 0.0f, 0.0f, 0.0f };
    if (!firstPlaneUpdate && dt > 0.0001f)
    {
        planeVel.x = (planePos.x - prevPlanePos.x) / dt;
        planeVel.y = (planePos.y - prevPlanePos.y) / dt;
        planeVel.z = (planePos.z - prevPlanePos.z) / dt;
    }

    if (plane.IsBoosting())
    {
        XMMATRIX rotMat = XMMatrixRotationQuaternion(plane.GetRotation());
        XMVECTOR forwardVec = XMVector3TransformNormal(XMVectorSet(0, 0, 1, 0), rotMat);
        XMVECTOR backwardVec = XMVectorNegate(forwardVec);
        XMFLOAT3 backwardDir;
        XMStoreFloat3(&backwardDir, backwardVec);

        for (int i = 0; i < 3; i++)
        {
            SpawnFlameParticles(currentEnginePos[i], planeVel, backwardDir);
            SpawnSmokeParticles(currentEnginePos[i], planeVel, backwardDir);
        }
    }

    if (plane.IsBoosting())
    {
        XMMATRIX rotMat = XMMatrixRotationQuaternion(plane.GetRotation());
        XMVECTOR forwardVec = XMVector3TransformNormal(XMVectorSet(0, 0, 1, 0), rotMat);
        XMVECTOR backwardVec = XMVectorNegate(forwardVec);
        XMFLOAT3 backwardDir;
        XMStoreFloat3(&backwardDir, backwardVec);

        for (int i = 0; i < 3; i++)
        {
            SpawnFlameParticles(currentEnginePos[i], planeVel, backwardDir);
            SpawnSmokeParticles(currentEnginePos[i], planeVel, backwardDir);
        }

        // ★両翼の蒸気トレイルを追加
        for (int i = 0; i < 2; i++)
        {
            XMVECTOR localOffset = XMVectorSet(
                wingVaporOffsets[i].x, wingVaporOffsets[i].y, wingVaporOffsets[i].z, 0.0f);
            XMVECTOR worldOffset = XMVector3Rotate(localOffset, plane.GetRotation());
            XMVECTOR wingPosV = planePosV + worldOffset;

            XMFLOAT3 wingPos;
            XMStoreFloat3(&wingPos, wingPosV);

            SpawnWingVapor(wingPos, planeVel, backwardDir);
        }
    }

    for (auto& e : enemies)
    {
        e.UpdateAI(dt, planePos);
    }
    const float bulletRadius = 0.1f;
    const auto& bullets = weapon.GetBullets();

    // ★自機弾 vs 敵 の当たり判定(追加)
    for (size_t bi = 0; bi < bullets.size(); )
    {
        bool hit = false;
        for (auto& e : enemies)
        {
            if (e.isDestroyed) continue;

            if (e.CheckHit(bullets[bi].position, bulletRadius))
            {
                e.TakeDamage(bullets[bi].damage);
                weapon.RemoveBulletAt(bi);
                hit = true;
                break; // この弾はもう消えたので敵ループを抜ける
            }
        }

        if (!hit)
        {
            ++bi;
        }
        // hitした場合はRemoveBulletAtで弾が減っているので、biはインクリメントしない
    }

    // ★敵弾 vs 自機 の当たり判定
    for (auto& e : enemies)
    {
        for (size_t i = 0; i < e.bullets.size(); )
        {
            XMVECTOR bpos = XMLoadFloat3(&e.bullets[i].position);
            float dist = XMVectorGetX(XMVector3Length(bpos - planePosV));

            if (dist <= plane.hitRadius)
            {
                plane.TakeDamage(e.bullets[i].damage);
                e.bullets.erase(e.bullets.begin() + i);
            }
            else
            {
                ++i;
            }
        }
    }

    if (plane.IsDead())
    {
        // 暫定：敗北専用シーンが無いのでResultへ遷移
        RequestSceneChange(SceneID::Result);
    }

    prevPlanePos = planePos;
    firstPlaneUpdate = false;

    UpdateFlameParticles(dt);
    UpdateSmokeParticles(dt);
    if (CheckClearCondition())
    {
        RequestSceneChange(SceneID::Result);
    }
}

void GameScene::Render()
{
    // ImGuiフレーム開始
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    renderer.Begin();

    XMMATRIX rotMat = XMMatrixRotationQuaternion(plane.GetRotation());
    XMVECTOR shipForward = XMVector3TransformNormal(XMVectorSet(0, 0, 1, 0), rotMat);

    MatrixBuffer skyTop;
    skyTop.world = XMMatrixTranspose(XMMatrixTranslation(camera.position.x, 100.0f, camera.position.z));
    skyTop.view = XMMatrixTranspose(camera.GetViewMatrix());
    skyTop.proj = XMMatrixTranspose(XMMatrixPerspectiveFovLH(XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f));
    renderer.SetMatrix(skyTop);
    renderer.DrawSkyTop();
    

    MatrixBuffer skyBottom;
    skyBottom.world = XMMatrixTranspose(XMMatrixTranslation(camera.position.x, -100.0f, camera.position.z));
    skyBottom.view = XMMatrixTranspose(camera.GetViewMatrix());
    skyBottom.proj = XMMatrixTranspose(XMMatrixPerspectiveFovLH(XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f));
    renderer.SetMatrix(skyBottom);
    renderer.DrawSkyBottom();
    
    XMFLOAT3 planePosForCloud = plane.GetPosition();
    const float cloudAltitudeOffset = 15.0f; // 自機より少し上に浮かせる
    renderer.DrawClouds(
        camera.position.x,
        planePosForCloud.y + cloudAltitudeOffset,
        camera.position.z,
        camera.GetViewMatrix(),
        XMMatrixPerspectiveFovLH(XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f)
    );

    MatrixBuffer grid;
    grid.world = XMMatrixIdentity();
    grid.view = XMMatrixTranspose(camera.GetViewMatrix());
    grid.proj = XMMatrixTranspose(XMMatrixPerspectiveFovLH(XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f));
    renderer.SetMatrix(grid);
    renderer.DrawGrid();

    XMFLOAT3 planePos = plane.GetPosition();
    XMMATRIX rot = XMMatrixRotationQuaternion(plane.GetRotation());
    const float modelScale = 0.005f;
    MatrixBuffer mb;
    mb.world = XMMatrixTranspose(
        XMMatrixScaling(modelScale, modelScale, modelScale) * rot *
        XMMatrixTranslation(planePos.x, planePos.y, planePos.z));
    mb.view = XMMatrixTranspose(camera.GetViewMatrix());
    mb.proj = XMMatrixTranspose(XMMatrixPerspectiveFovLH(XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f));
    playerModel.Draw(renderer, mb);

    for (auto& e : enemies)
    {
        if (e.isDestroyed) continue;
        XMMATRIX enemyRot = XMMatrixRotationQuaternion(e.rotation);

        MatrixBuffer emb;
        emb.world = XMMatrixTranspose(
            XMMatrixScaling(modelScale, modelScale, modelScale) * enemyRot *
            XMMatrixTranslation(e.position.x, e.position.y, e.position.z));
        emb.view = XMMatrixTranspose(camera.GetViewMatrix());
        emb.proj = XMMatrixTranspose(XMMatrixPerspectiveFovLH(XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f));
        enemyModel.Draw(renderer, emb);
    }

    renderer.DrawFlameParticles(
        flameParticles,
        camera.GetViewMatrix(),
        XMMatrixPerspectiveFovLH(XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f),
        shipForward
    );
    renderer.DrawFlameParticles(
        flameParticles,
        camera.GetViewMatrix(),
        XMMatrixPerspectiveFovLH(XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f),
        shipForward
    );

    renderer.DrawSmokeParticles(
        smokeParticles,
        camera.GetViewMatrix(),
        XMMatrixPerspectiveFovLH(XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f)
    );

    if (plane.IsBoosting())
    {
        for (auto& offset : engineOffsets)
        {
            XMVECTOR localOffset = XMVectorSet(offset.x, offset.y, offset.z, 0.0f);
            XMVECTOR worldOffset = XMVector3Rotate(localOffset, plane.GetRotation());
            XMVECTOR enginePosV = XMLoadFloat3(&planePos) + worldOffset;

            XMFLOAT3 enginePos;
            XMStoreFloat3(&enginePos, enginePosV);

            XMVECTOR camPos = XMLoadFloat3(&camera.position);
            XMVECTOR forward = XMVector3Normalize(camPos - enginePosV);
            XMVECTOR worldUp = XMVectorSet(0, 1, 0, 0);
            XMVECTOR right = XMVector3Normalize(XMVector3Cross(worldUp, forward));
            XMVECTOR up = XMVector3Cross(forward, right);

            XMMATRIX billboardRot(right, up, forward, XMVectorSet(0, 0, 0, 1));

            MatrixBuffer gm;
            gm.world = XMMatrixTranspose(billboardRot * XMMatrixTranslation(enginePos.x, enginePos.y, enginePos.z));
            gm.view = XMMatrixTranspose(camera.GetViewMatrix());
            gm.proj = XMMatrixTranspose(XMMatrixPerspectiveFovLH(XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f));
            renderer.SetMatrix(gm);
            renderer.DrawEngineGlow();
        }
    }

    for (const auto& bullet : weapon.GetBullets())
    {
        MatrixBuffer bm;
        bm.world = XMMatrixTranslation(bullet.position.x, bullet.position.y, bullet.position.z);
        bm.world = XMMatrixTranspose(bm.world);
        bm.view = XMMatrixTranspose(camera.GetViewMatrix());
        bm.proj = XMMatrixTranspose(XMMatrixPerspectiveFovLH(XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f));
        renderer.SetMatrix(bm);
        renderer.DrawBullet();
    }

    // 敵弾の描画
    for (auto& e : enemies)
    {
        for (const auto& bullet : e.bullets)
        {
            MatrixBuffer bm;
            bm.world = XMMatrixTranspose(XMMatrixTranslation(bullet.position.x, bullet.position.y, bullet.position.z));
            bm.view = XMMatrixTranspose(camera.GetViewMatrix());
            bm.proj = XMMatrixTranspose(XMMatrixPerspectiveFovLH(XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f));
            renderer.SetMatrix(bm);
            renderer.DrawBullet();
        }
    }
    renderer.DrawSpeedLines(plane.GetSpeedLineIntensity(), plane.GetSpeedLineTime());

    renderer.DrawSpeedLines(plane.GetSpeedLineIntensity(), plane.GetSpeedLineTime());

    // ImGui UIを積む(実際の描画はここ)
    DrawDebugUI();

    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    renderer.End();
}

void GameScene::OnMouseMove(int x, int y)
{
    plane.OnMouseMove(x, y);
}

void GameScene::OnMouseWheel(int delta)
{
    camera.Zoom(delta > 0 ? 1.0f : -1.0f);
}