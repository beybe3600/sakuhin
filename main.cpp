#include <Windows.h>
#include "Window.h"
#include "SceneManager.h"
#include "Renderer.h"
#include <Shlwapi.h>

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow)
{
    WCHAR path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    PathRemoveFileSpecW(path);
    SetCurrentDirectoryW(path);

    Window window;

    // ★HWNDが必要なRendererより先にWindowだけ作る（SceneManagerはまだ無いのでnullptr）
    if (!window.Create(hInstance, nCmdShow, 1280, 720, L"DirectX FPS Game", nullptr))
        return -1;

    Renderer renderer;
    if (!renderer.Init(window.GetHWND(), 1280, 720))
        return -1;

    // ★空・海・炎テクスチャはここで1回だけ読み込む（GameSceneの再突入では読み込まない）
    renderer.LoadSkyTextures(L"Assets/Skybox/sky.png", L"Assets/Skybox/sea.png");
    renderer.LoadFlameTexture(L"Assets/Effects/flame.png");

    SceneManager sceneManager(renderer);
    window.BindSceneManager(&sceneManager);

    DWORD last = timeGetTime();

    while (window.ProcessMessage())
    {
        DWORD now = timeGetTime();
        float dt = (now - last) / 1000.0f;
        last = now;
        if (dt > 0.1f) dt = 0.1f;

        sceneManager.Update(dt);
        sceneManager.Render();
    }
    return 0;
}