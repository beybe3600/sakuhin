#include <Windows.h>
#include "Window.h"
#include "Game.h"

#include <Shlwapi.h>  // PathRemoveFileSpecW に必要

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow)
{
    // exe のパスを取得
    WCHAR path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);

    // exe のフォルダ部分だけにする
    PathRemoveFileSpecW(path);

    // カレントディレクトリを exe と同じに設定
    SetCurrentDirectoryW(path);

    Window window;
    Game game;
    if (!window.Create(hInstance, nCmdShow, 1280, 720, L"DirectX FPS Game",&game))
        return -1;

    if (!game.Init(window.GetHWND()))
        return -1;

    while (window.ProcessMessage())
    {
        game.Update();
        game.Render();
    }

    return 0;
}

