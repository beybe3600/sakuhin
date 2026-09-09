#include <Windows.h>
#include "Window.h"
#include "SceneManager.h"
#include "Renderer.h"
#include <Shlwapi.h>
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow)
{
    WCHAR path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    PathRemoveFileSpecW(path);
    SetCurrentDirectoryW(path);

    Window window;
    if (!window.Create(hInstance, nCmdShow, 1280, 720, L"DirectX FPS Game", nullptr))
        return -1;

    Renderer renderer;
    if (!renderer.Init(window.GetHWND(), 1280, 720))
        return -1;

    renderer.LoadSkyTextures(L"Assets/Skybox/sky.png", L"Assets/Skybox/sea.png");

    // ★ここにImGui初期化を追加(Renderer初期化の後、メインループの前)
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    ImFontConfig fontConfig;
    fontConfig.MergeMode = false;
    io.Fonts->AddFontFromFileTTF(
        "C:\\Windows\\Fonts\\meiryo.ttc",   // Windows標準の日本語フォント
        18.0f,                               // フォントサイズ
        &fontConfig,
        io.Fonts->GetGlyphRangesJapanese()   // 日本語文字範囲を指定
    );
    ImGui_ImplWin32_Init(window.GetHWND());
    ImGui_ImplDX11_Init(renderer.device, renderer.context);

    SceneManager sceneManager(renderer);
    window.BindSceneManager(&sceneManager);

    DWORD last = timeGetTime();
    while (window.ProcessMessage())
    {
        // ウィンドウサイズが変わっていたら、描画命令を積む前にバックバッファを作り直す。
        // 描画中にRTVを差し替えると危険なので、必ずループの先頭で行う。
        int newWidth = 0, newHeight = 0;
        if (window.ConsumePendingResize(newWidth, newHeight))
            renderer.Resize(newWidth, newHeight);

        DWORD now = timeGetTime();
        float dt = (now - last) / 1000.0f;
        last = now;
        if (dt > 0.1f) dt = 0.1f;

        sceneManager.Update(dt);
        sceneManager.Render();
    }

    // ★終了処理(メインループを抜けた後)
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    return 0;
}