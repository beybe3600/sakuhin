#pragma once
#include <Windows.h>
class SceneManager; // ÅöGameÇ©ÇÁç∑Çµë÷Ç¶

class Window
{
public:
    Window() : hwnd(nullptr), sceneManager(nullptr) {}
    bool Create(HINSTANCE hInstance, int nCmdShow, int width, int height, const wchar_t* title, SceneManager* scenePtr);
    void BindSceneManager(SceneManager* scenePtr) { sceneManager = scenePtr; } // Åöí«â¡
    bool ProcessMessage();
    HWND GetHWND() const { return hwnd; }

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    HWND hwnd;
    SceneManager* sceneManager; // ÅöGame*Ç©ÇÁç∑Çµë÷Ç¶
};