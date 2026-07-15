#pragma once
#include "Renderer.h"
#include "Camera.h"
#include "Plane.h"
#include"ModelLoader.h"
class Game
{
public:
    bool Init(HWND hwnd);
    void Update();
    void Render();
    void OnMouseMove(int x, int y);
    void OnMouseWheel(int delta);

private:
    float CalcDeltaTime();
    std::vector<Renderer::Vertex> modelVerts; // 読み込んだ頂点を保持（Init中のみ使用）
    std::vector<uint32_t> modelIdx;
private:
    Renderer renderer;
    Camera camera;
    Plane plane;
};