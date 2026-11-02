#include "Window.h"
#include <windowsx.h>
#include "SceneManager.h"
#include "imgui.h"
#include "imgui_impl_win32.h" 
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
bool Window::Create(HINSTANCE hInstance, int nCmdShow, int width, int height, const wchar_t* title, SceneManager* scenePtr)
{
    sceneManager = scenePtr;

    WNDCLASSEX wc{};
    wc.cbSize = sizeof(WNDCLASSEX);
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"DXWindowClass";
    RegisterClassEx(&wc);

    hwnd = CreateWindowEx(
        0,
        wc.lpszClassName,
        title,
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        width, height,
        nullptr, nullptr, hInstance, this
    );
    if (!hwnd) return false;

    ShowWindow(hwnd, nCmdShow);
    return true;
}

bool Window::ConsumePendingResize(int& outWidth, int& outHeight)
{
    if (!resizePending) return false;

    outWidth = pendingWidth;
    outHeight = pendingHeight;
    resizePending = false;
    return true;
}

bool Window::ProcessMessage()
{
    MSG msg{};
    while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
    {
        if (msg.message == WM_QUIT)
            return false;
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return true;
}

LRESULT CALLBACK Window::WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam))
        return true;

    Window* window = nullptr;
    if (msg == WM_NCCREATE)
    {
        CREATESTRUCT* cs = reinterpret_cast<CREATESTRUCT*>(lParam);
        window = reinterpret_cast<Window*>(cs->lpCreateParams);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)window);
    }
    else
    {
        window = reinterpret_cast<Window*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    }

    // WM_SIZE は SceneManager をバインドする前(ウィンドウ生成中)にも飛んでくるので、
    // 下の sceneManager 必須のブロックとは分けて処理する。
    // 最小化は 0x0 で来るため無視する。実際のリサイズはメインループ側で行う。
    if (window && msg == WM_SIZE && wParam != SIZE_MINIMIZED)
    {
        window->pendingWidth = LOWORD(lParam);
        window->pendingHeight = HIWORD(lParam);
        window->resizePending = true;
    }

    if (window && window->sceneManager)
    {
        switch (msg)
        {
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_MOUSEMOVE:
        {
            int x = LOWORD(lParam);
            int y = HIWORD(lParam);
            window->sceneManager->OnMouseMove(x, y);
            break;
        }
        case WM_MOUSEWHEEL:
        {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            window->sceneManager->OnMouseWheel(delta);
            break;
        }
        }
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}