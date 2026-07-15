#include "Game.h"
#include <stdio.h>
#include <direct.h>
bool Game::Init(HWND hwnd)
{
    if (!renderer.Init(hwnd, 1280, 720)) return false;

    std::vector<Renderer::ModelVertex> verts; 
    std::vector<uint32_t> idx;
    if (LoadObjModel("Assets/StarSparrow/StarSparrow01.obj", verts, idx))
    {
        renderer.CreateModelBuffers(verts, idx);
        renderer.LoadModelTexture(L"Assets/StarSparrow/Textures/StarSparrow_Blue.png");
    }
    else
    {
        OutputDebugStringA("戦闘機モデルの読み込みに失敗しました\n");
    }

    renderer.CreateSkyPlanes();
    renderer.LoadSkyTextures(
        L"Assets/Skybox/sky.png",
        L"Assets/Skybox/sea.png"
    );

    return true;
}

void Game::OnMouseWheel(int delta)
{
    camera.Zoom(delta > 0 ? 1.0f : -1.0f);
}

float Game::CalcDeltaTime()
{
    static DWORD last = timeGetTime();
    DWORD now = timeGetTime();
    float dt = (now - last) / 1000.0f;
    last = now;
    if (dt > 0.1f) dt = 0.1f;
    return dt;
}

void Game::Update()
{
    float dt = CalcDeltaTime();

    plane.Update(dt);
    camera.FollowTarget(plane.GetPosition(), plane.GetCameraRotation(), dt, plane.IsBoosting()); // dt追加
}

void Game::Render()
{
    renderer.Begin();

    // ===== 空の板 =====
    MatrixBuffer skyTop;
    skyTop.world = XMMatrixTranspose(
        XMMatrixTranslation(camera.position.x, 100.0f, camera.position.z)
    );
    skyTop.view = XMMatrixTranspose(camera.GetViewMatrix());
    skyTop.proj = XMMatrixTranspose(XMMatrixPerspectiveFovLH(
        XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f));
    renderer.SetMatrix(skyTop);
    renderer.DrawSkyTop();

    // ===== 海の板 =====
    MatrixBuffer skyBottom;
    skyBottom.world = XMMatrixTranspose(
        XMMatrixTranslation(camera.position.x, -100.0f, camera.position.z) // ← ここが高さ
    );
    skyBottom.view = XMMatrixTranspose(camera.GetViewMatrix());
    skyBottom.proj = XMMatrixTranspose(XMMatrixPerspectiveFovLH(
        XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f));
    renderer.SetMatrix(skyBottom);
    renderer.DrawSkyBottom();

    // ===== グリッド =====
    MatrixBuffer grid;
    grid.world = XMMatrixIdentity();
    grid.view = XMMatrixTranspose(camera.GetViewMatrix());
    grid.proj = XMMatrixTranspose(XMMatrixPerspectiveFovLH(
        XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f));
    renderer.SetMatrix(grid);
    renderer.DrawGrid();

    // ===== モデル =====
    XMFLOAT3 planePos = plane.GetPosition();
    XMMATRIX rot = XMMatrixRotationQuaternion(plane.GetRotation());
    const float modelScale = 0.005f;

    MatrixBuffer mb;
    mb.world = XMMatrixTranspose(
        XMMatrixScaling(modelScale, modelScale, modelScale) *
        rot *
        XMMatrixTranslation(planePos.x, planePos.y, planePos.z)
    );
    mb.view = XMMatrixTranspose(camera.GetViewMatrix());
    mb.proj = XMMatrixTranspose(XMMatrixPerspectiveFovLH(
        XM_PIDIV4, 1280.0f / 720.0f, 0.1f, 1000.0f));
    renderer.SetMatrix(mb);
    renderer.DrawModel();

    renderer.End();
}


void Game::OnMouseMove(int x, int y)
{
    plane.OnMouseMove(x, y);
}