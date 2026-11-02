#include <Windows.h>
#include "Window.h"
#include "SceneManager.h"
#include "Renderer.h"
#include <Shlwapi.h>
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "Profiler.h"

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

    // 計測器の初期化。GPU時間はデバイスのタイムスタンプクエリで測るので、
    // Renderer初期化のあとに渡す。
    Profiler::Get().Init(renderer.device, renderer.context);
    Profiler::Get().vsyncFlag = &renderer.vsync;   // 性能タブからVSyncを切り替えられるようにする

    SceneManager sceneManager(renderer);
    window.BindSceneManager(&sceneManager);

    while (window.ProcessMessage())
    {
        Profiler::Get().BeginFrame();

        // ウィンドウサイズが変わっていたら、描画命令を積む前にバックバッファを作り直す。
        // 描画中にRTVを差し替えると危険なので、必ずループの先頭で行う。
        int newWidth = 0, newHeight = 0;
        if (window.ConsumePendingResize(newWidth, newHeight))
            renderer.Resize(newWidth, newHeight);

        // dtはQueryPerformanceCounter基準。timeGetTimeは分解能が1～16msあり、
        // フレーム時間のグラフが階段状になって実態が読めなくなる。
        float dt = Profiler::Get().GetLastFrameSeconds();
        if (dt > 0.1f) dt = 0.1f;

        { PROFILE_SCOPE(u8"Update"); sceneManager.Update(dt); }
        { PROFILE_SCOPE(u8"Render"); sceneManager.Render(); }

        Profiler::Get().EndFrame();
    }

    // ★終了処理(メインループを抜けた後)
    Profiler::Get().Shutdown();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    return 0;
}