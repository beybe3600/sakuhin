#pragma once
#include <Windows.h>

class Game; // 前方宣言

class Window
{
public:
    Window() : hwnd(nullptr), game(nullptr) {}

    bool Create(HINSTANCE hInstance, int nCmdShow, int width, int height, const wchar_t* title, Game* gamePtr);

    bool ProcessMessage();

    HWND GetHWND() const { return hwnd; }

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    HWND hwnd;
    Game* game; // ★ Game へのポインタを保持
};
