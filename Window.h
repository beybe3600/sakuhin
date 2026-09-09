#pragma once
#include <Windows.h>
class SceneManager; // ★Gameから差し替え

class Window
{
public:
    Window() : hwnd(nullptr), sceneManager(nullptr) {}
    bool Create(HINSTANCE hInstance, int nCmdShow, int width, int height, const wchar_t* title, SceneManager* scenePtr);
    void BindSceneManager(SceneManager* scenePtr) { sceneManager = scenePtr; } // ★追加
    bool ProcessMessage();
    HWND GetHWND() const { return hwnd; }

    // WM_SIZEで受け取ったサイズをここに溜めておき、メインループ側で取り出す。
    // メッセージ処理の中で直接スワップチェーンを作り直すと、
    // ImGuiがフレームを組み立てている最中にRTVが差し替わる危険があるため、
    // 実際のResizeはループの先頭で行う。
    // 戻り値: サイズ変更が溜まっていればtrue(このとき溜めた分はクリアされる)
    bool ConsumePendingResize(int& outWidth, int& outHeight);

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    HWND hwnd;
    SceneManager* sceneManager; // ★Game*から差し替え

    // WM_SIZEで受け取ったサイズの保留場所
    bool resizePending = false;
    int  pendingWidth = 0;
    int  pendingHeight = 0;
};