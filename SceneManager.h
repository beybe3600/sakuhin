#pragma once
#include <memory>
#include <Windows.h>
#include "Scene.h"
#include "Renderer.h"
#include "SoundSystem.h"

class SceneManager
{
public:
    SceneManager(Renderer& renderer, SoundSystem& sound);

    void Update(float dt);
    void Render();

    void OnMouseDelta(int dx, int dy);
    void OnMouseWheel(int delta);

private:
    void ChangeScene(SceneID id);
    std::unique_ptr<Scene> CreateScene(SceneID id);

    Renderer& renderer;
    SoundSystem& sound;
    std::unique_ptr<Scene> currentScene;
};