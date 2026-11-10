#pragma once
#include <memory>
#include <Windows.h>
#include "Scene.h"
#include "Renderer.h"

class SceneManager
{
public:
    explicit SceneManager(Renderer& renderer);

    void Update(float dt);
    void Render();

    void OnMouseDelta(int dx, int dy);
    void OnMouseWheel(int delta);

private:
    void ChangeScene(SceneID id);
    std::unique_ptr<Scene> CreateScene(SceneID id);

    Renderer& renderer;
    std::unique_ptr<Scene> currentScene;
};