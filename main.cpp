#include <Windows.h>
#include "Window.h"
#include "SceneManager.h"
#include "Renderer.h"
#include <Shlwapi.h>
#include <exception>
#include <string>
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "Profiler.h"
#include "SoundSystem.h"

namespace
{
    // 配布先で起動に失敗したとき、黙って終了せず理由を見せる
    void ShowFatalError(const wchar_t* message)
    {
        MessageBoxW(nullptr, message, L"BlackImpulse - 起動エラー", MB_OK | MB_ICONERROR);
    }

    // 日本語フォントを環境にあるものから選ぶ。どれも無ければ ImGui 内蔵フォントを使う。
    // 存在しないファイルを AddFontFromFileTTF に渡すとアサート/空フォントになるので先に確認する。
    void LoadUIFont(ImGuiIO& io)
    {
        const char* candidates[] =
        {
            "C:\\Windows\\Fonts\\meiryo.ttc",    // メイリオ
            "C:\\Windows\\Fonts\\YuGothM.ttc",   // 游ゴシック
            "C:\\Windows\\Fonts\\msgothic.ttc",  // MS ゴシック
        };

        for (const char* fontPath : candidates)
        {
            if (!PathFileExistsA(fontPath)) continue;

            ImFontConfig fontConfig;
            fontConfig.MergeMode = false;
            if (io.Fonts->AddFontFromFileTTF(fontPath, 18.0f, &fontConfig,
                                             io.Fonts->GetGlyphRangesJapanese()))
                return;
        }

        io.Fonts->AddFontDefault();
    }

    // タイトル・リザルトの大きな文字の書体。2つめのフォント(Fonts[1])として読み込む。
    // Bahnschrift(角ばったDIN系)はWindows 10以降に標準で入っているので配布先でも使える。
    // どれも無ければ読み込まず、GameSceneはUIフォント(Fonts[0])で描く
    void LoadDisplayFont(ImGuiIO& io)
    {
        const char* candidates[] =
        {
            "C:\\Windows\\Fonts\\bahnschrift.ttf",
            "C:\\Windows\\Fonts\\segoeuib.ttf",
            "C:\\Windows\\Fonts\\arialbd.ttf",
        };

        for (const char* fontPath : candidates)
        {
            if (!PathFileExistsA(fontPath)) continue;
            if (io.Fonts->AddFontFromFileTTF(fontPath, 64.0f))
                return;
        }
    }

    int RunGame(HINSTANCE hInstance, int nCmdShow)
    {
        Window window;
        if (!window.Create(hInstance, nCmdShow, 1280, 720, L"BlackImpulse", nullptr))
        {
            ShowFatalError(L"ウィンドウの作成に失敗しました。");
            return -1;
        }

        Renderer renderer;
        if (!renderer.Init(window.GetHWND(), 1280, 720))
        {
            ShowFatalError(L"DirectX 11 の初期化に失敗しました。\n"
                           L"グラフィックドライバーが最新か確認してください。");
            return -1;
        }

        renderer.LoadSkyTextures(L"Assets/Skybox/sky.png", L"Assets/Skybox/sea.png");

        // ★ここにImGui初期化を追加(Renderer初期化の後、メインループの前)
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        ImGui::StyleColorsDark();
        LoadUIFont(io);
        LoadDisplayFont(io);   // UIフォントより後。最初に読んだフォントがImGuiの既定になるため
        ImGui_ImplWin32_Init(window.GetHWND());
        ImGui_ImplDX11_Init(renderer.device, renderer.context);

        // 計測器の初期化。GPU時間はデバイスのタイムスタンプクエリで測るので、
        // Renderer初期化のあとに渡す。
        Profiler::Get().Init(renderer.device, renderer.context);
        Profiler::Get().vsyncFlag = &renderer.vsync;   // 性能タブからVSyncを切り替えられるようにする

        // 音はシーンより長生きさせる。リトライでGameSceneが作り直されてもwavを読み直さない。
        // sceneManagerより先に宣言しておくと、破棄はsceneManager(音を参照するGameScene)の後になる
        SoundSystem sound;
        sound.Init();

        SceneManager sceneManager(renderer, sound);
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

            { PROFILE_SCOPE(u8"Update"); sceneManager.Update(dt); sound.Update(); }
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
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow)
{
    // 作業フォルダーを exe の場所にする(Assets と .cso を相対パスで読むため)
    WCHAR path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    PathRemoveFileSpecW(path);
    SetCurrentDirectoryW(path);

    // XAudio2(DirectXTKのAudio)はCOMの初期化を前提にしている
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    // .cso などが欠けていると LoadFile が例外を投げる。捕まえずに落ちると
    // クラッシュダイアログになるので、原因を表示してから終了する。
    try
    {
        return RunGame(hInstance, nCmdShow);
    }
    catch (const std::exception& e)
    {
        std::wstring msg = L"必要なファイルの読み込みに失敗しました。\n"
                           L"zip をすべて展開してから、フォルダーの中身をそろえて起動してください。\n\n";
        const int len = MultiByteToWideChar(CP_ACP, 0, e.what(), -1, nullptr, 0);
        if (len > 1)
        {
            std::wstring detail(static_cast<size_t>(len - 1), L'\0');
            MultiByteToWideChar(CP_ACP, 0, e.what(), -1, &detail[0], len);
            msg += detail;
        }
        ShowFatalError(msg.c_str());
    }
    catch (...)
    {
        ShowFatalError(L"予期しないエラーが発生したため終了します。");
    }
    return -1;
}
